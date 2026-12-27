from pathlib import Path
import hashlib, json, os, sys, subprocess, concurrent.futures
import argparse
ROOT=Path(__file__).resolve().parent
PORTS=Path(os.environ["PCNATIVE_ROOT"])/"ports" if "PCNATIVE_ROOT" in os.environ else ROOT.parent
DEPS=Path(os.environ.get("PCNATIVE_DEPS_ROOT", "/Volumes/Swap/Recomp-Stuff/PCNative"))
COMPILER=PORTS/"fizzwizzle/recompiler"
NATIVE=DEPS/"sources/pcrecomp/runtime/win32hle"
ENGINE=DEPS/"sources/pcrecomp/runtime/recomp32"
TOOLS=DEPS/"tools/enigmo/python"
sys.path[:0]=[str(TOOLS),str(COMPILER),str(PORTS/"anno1602")]
from build_recomp import discover,write_if_changed
import recomp
from lifter_extensions import compiler_type

class EnigmoCompiler(compiler_type(recomp.Recompiler)):
    def insn(self, ins, start, end):
        # MSVC uses REP RET as a branch-prediction hint on older x86 CPUs.
        if ins.mnemonic == "repz ret" and ins.bytes == b"\xf3\xc3":
            return [f"ABI_CHECK(0x{start:08X}u); c->esp += 4; return;"]
        code = super().insn(ins,start,end)
        # 2.05, directly after loading Preferences and before initializing UI.
        if ins.address == 0x40d81d:
            if ins.mnemonic != "call" or ins.op_str != "0x4137a0":
                raise ValueError("Unexpected Enigmo preference loader")
            return ["extern void enigmo_apply_language(void); enigmo_apply_language();",
                    "extern void enigmo_game_text(void); enigmo_game_text();", *code]
        if ins.address == 0x414929:
            if ins.mnemonic != "call" or ins.op_str != "0x415420":
                raise ValueError("Unexpected Enigmo preferences exit")
            return ["extern void enigmo_game_text(void); enigmo_game_text();", *code]
        # The pause dialog copies its three labels into a local array before
        # measuring their widths and building the matching mouse hit areas.
        if ins.address == 0x40bf66:
            if ins.bytes != bytes.fromhex("8d74342c"):
                raise ValueError("Unexpected Enigmo pause menu")
            return [*code, "extern void enigmo_pause_text(uint32_t); enigmo_pause_text(c->esi);"]
        # Group 1 holds the HUD, level editor buttons and victory message.
        if ins.address == 0x420fb2:
            if ins.mnemonic != "call" or ins.op_str != "0x4193f0":
                raise ValueError("Unexpected Enigmo sprite loader")
            return [*code, "extern void enigmo_sprite_texture(unsigned, unsigned);",
                    "if (M32(c->ebp + 8) == 1) enigmo_sprite_texture(M32(c->esp + 0x38), c->eax);"]
        # Use the Windows key-down state for F1, just as the pause key uses it.
        if ins.address == 0x420262:
            if ins.bytes != bytes.fromhex("f7052c664f0000000100"):
                raise ValueError("Unexpected Enigmo preferences shortcut")
            return [line.replace("0x4F662Cu", "0x4F65CCu") for line in code]
        # The Windows version resource lookup has no .exe on macOS. Display
        # the verified game's version when the lookup returns "unknown".
        if ins.address == 0x40fdfc:
            if ins.bytes != bytes.fromhex("8d442424"):
                raise ValueError("Unexpected Enigmo version label")
            return [*code, 'if (!memcmp(G + c->eax, "unknown", 8)) memcpy(G + c->eax, "2.05", 5);']
        # Localize pictures before the game splits them into textures.
        if ins.address == 0x410c4a:
            if ins.op_str != "eax, dword ptr [esp + 0x2c]":
                raise ValueError("Unexpected Enigmo picture loader")
            return [*code, "extern void enigmo_picture(uint32_t, uint32_t);",
                    "enigmo_picture(M32(c->esp + 0xe8), c->eax);"]
        return code


IMAGE="d9b6040a51c813144b3d9560ba6bf658286fe3cec42c6eb170733a8bdc1fe0f4"

def lift(build, seeds):
    pe=recomp.PE(str(build/"game.exe"),expected_sha256=IMAGE)
    functions, info=discover(pe,seeds)
    rc=EnigmoCompiler(pe=pe,functions={a:limit for a,limit,_ in functions},mw_patches=False,import_thunks=True)
    rc.calls=True
    groups={}
    bodies=[]
    traps=[]
    for a,limit,name in functions:
        code,why=rc.translate(a,limit)
        if not code:
            traps.append((hex(a),why))
            code=f"void f_{a:08X}(Cpu*c) {{ untranslated(c,0x{a:08X}u); }}"
        if "untranslated(c," in code:
            traps.extend((hex(a),line.strip()[:160]) for line in code.splitlines() if line.strip().startswith("untranslated(c,"))
        bodies.append(a)
        groups.setdefault(a//0x5000,[]).append(code)
    gen=build/"gen"
    gen.mkdir(exist_ok=True)
    write_if_changed(gen/"funcs.h",'#pragma once\n#include "cpu_extensions.h"\nvoid untranslated(Cpu*,uint32_t);\n'+''.join(f"void f_{a:08X}(Cpu*);\n" for a in bodies))
    table='#include "funcs.h"\n'
    table+='const uint32_t guest_func_addr[] = {'+','.join(hex(a)+'u' for a in bodies)+'};\n'
    table+='void (*const guest_func_ptr[])(Cpu*) = {'+','.join(f'f_{a:08X}' for a in bodies)+'};\n'
    table+=f'const unsigned guest_func_count={len(bodies)};\n'
    write_if_changed(gen/"table.c",table)
    for index,group in groups.items():
        write_if_changed(gen/f"game_{index:04x}.c",'#include "funcs.h"\n'+'\n\n'.join(group))
    (gen/"report.json").write_text(json.dumps(info|{"traps":traps,"seeds":seeds},indent=2))
    print("Translated",len(bodies),"entries",len(traps),"traps",flush=True)
    print(traps[:2],flush=True)

def compile_objects(build, files, flags, jobs=10):
    objdir=build/"obj"
    objdir.mkdir(exist_ok=True)
    def compile_one(source):
        obj=objdir/(source.stem+".o")
        dep=obj.with_suffix(".d")
        stamp=obj.with_suffix(".flags")
        settings=json.dumps(flags+ [str(source)])
        if obj.exists() and stamp.exists() and stamp.read_text()==settings and dep.exists():
            names=dep.read_text().replace("\\\n"," ").split()[1:]
            if all(Path(path).exists() and Path(path).stat().st_mtime_ns<obj.stat().st_mtime_ns for path in names):
                return obj
        if source.suffix==".m":
            flags_for_file=flags+["-fobjc-arc"]
        else:
            flags_for_file=flags
        cmd=["clang","-arch","arm64","-mmacosx-version-min=26.6","-gline-tables-only","-Wno-deprecated-declarations","-frounding-math","-MMD","-MF",str(dep),*flags_for_file,"-c",str(source),"-o",str(obj)]
        r=subprocess.run(cmd,capture_output=True,text=True)
        if r.returncode:
            raise RuntimeError(f"{source.name}\n"+r.stderr[:900])
        stamp.write_text(settings)
        return obj
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        return list(pool.map(compile_one,files))

def includes(build):
    return ["-I"+str(x) for x in (ROOT,COMPILER,PORTS/"anno1602",NATIVE,ENGINE,build/"gen",Path("/opt/homebrew/include"))]

def compile_guest(build):
    files=sorted((build/"gen").glob("game_*.c"))+[build/"gen/table.c"]
    objects=compile_objects(build,files,includes(build)+["-O1","-ffp-contract=off","-fno-global-isel","-mllvm","-aarch64-enable-copyelim=false"])
    print("Compiled",len(objects),"ARM64 objects")

def link(build):
    reference=NATIVE.parents[1]
    revision=subprocess.check_output(["git","-C",reference,"rev-parse","HEAD"],text=True).strip()
    if revision!="7f1de8658196bfbc116b426475df9c4471bb7c93":
        raise ValueError("Unexpected PCRecomp revision")
    subprocess.run(["git","-C",reference,"diff","--quiet","HEAD"],check=True)
    gen=build/"gen"
    addresses=[int(x,16) for x in __import__("re").findall(r"void f_([0-9A-F]+)\(Cpu", (gen/"funcs.h").read_text())]
    callbacks='#include "win32hle.h"\ntypedef struct Cpu Cpu;\nvoid enigmo_enter(void (*body)(Cpu*));\n'
    for address in addresses:
        name=f"f_{address:08X}"
        callbacks+=f"void {name}(Cpu*); static void b_{name}(void){{enigmo_enter({name});}}\n"
    callbacks+="const recomp_dispatch_entry_t recomp_dispatch_table[]={\n"
    callbacks+="".join(f"{{0x{a:08X}u,b_f_{a:08X}}},\n" for a in addresses)
    callbacks+=f"}};\nconst uint32_t recomp_dispatch_count={len(addresses)};\n"
    write_if_changed(gen/"callbacks.c",callbacks)
    files=[f for f in NATIVE.glob("*.c") if not f.name.endswith("_selftest.c")]
    module=(NATIVE/"module.c").read_text()
    old='"dplayx", "d3dim",'
    if module.count(old)!=1:
        raise ValueError("Unexpected module table")
    module=module.replace(old,old+' "d3d8", "dinput8", "wininet", "fmod",')
    write_if_changed(gen/"module.c",module)
    # The game's dialog helper uses GetMenu to retrieve child IDs.
    user32=(NATIVE/"user32.c").read_text()
    old="RET(x ? x->menu : 0u, 1);"
    if user32.count(old)!=1:
        raise ValueError("Unexpected GetMenu implementation")
    user32=user32.replace(old,"RET(x ? (x->style & WS_CHILD ? x->id : x->menu) : 0u, 1);")
    message="static void u_MessageBoxA(void) {"
    if user32.count(message)!=1:
        raise ValueError("Unexpected message box handler")
    user32=user32.replace(message, message + """
    extern int enigmo_message(uint32_t, uint32_t);
    int result = enigmo_message(A32(1), A32(2));
    if (result) RET(result, 4);""")
    write_if_changed(gen/"user32.c",user32)
    files=[f for f in files if f.name not in ("module.c","user32.c")]
    files.append(gen/"user32.c")
    screen=(NATIVE/"screen.c").read_text()
    old="static void present(int flip) {"
    if screen.count(old)!=1:
        raise ValueError("Unexpected screen presenter")
    screen=screen.replace(old,"SDL_Renderer *enigmo_renderer(void) {return g_ren;}\n"+old+"\n    if(g_ren) return;")
    write_if_changed(gen/"screen.c",screen)
    files=[f for f in files if f.name!="screen.c"]
    files.append(gen/"screen.c")
    files += [gen/"module.c",gen/"callbacks.c",*ROOT.glob("*.c"), ROOT/"dialogs.m", ROOT/"GameText.m", ROOT/"metal.m"]
    obj=compile_objects(build,files,includes(build)+["-O2"])
    obj+=sorted((build/"obj").glob("game_*.o"))+[build/"obj/table.o"]
    target=build/"enigmo-arm64"
    subprocess.run(["clang","-arch","arm64","-mmacosx-version-min=26.6",*obj,build/"Frameworks/libSDL2-2.0.0.dylib",build/"Frameworks/libSDL2_ttf-2.0.0.dylib","-Wl,-rpath,@executable_path/Frameworks","-Wl,-rpath,@executable_path/../Frameworks","/opt/homebrew/lib/libvorbisfile.a","/opt/homebrew/lib/libvorbis.a","/opt/homebrew/lib/libogg.a","-framework","AppKit","-framework","CoreGraphics","-framework","Metal","-framework","QuartzCore","-o",target], check=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("build",type=Path)
    parser.add_argument("--lift",action="store_true")
    parser.add_argument("--seed",type=lambda x:int(x,0),action="append",default=[])
    args=parser.parse_args()
    if args.lift:lift(args.build,args.seed)
    compile_guest(args.build)
    link(args.build)
