from pathlib import Path
import hashlib, json, zipfile, shutil
import sys
from build import IMAGE

def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()

def create(build, destination):
    game=build/"game.exe"
    if digest(game)!=IMAGE:
        raise ValueError("Unexpected Enigmo Deluxe build")
    data=build/"GameData/Data"
    sources={"Enigmo Deluxe.exe":game}
    for path in sorted(data.rglob("*")):
        if path.is_file() and path.suffix.lower() not in (".ogg",".avi"):
            sources[path.relative_to(data.parent).as_posix()]=path
    manifest={}
    with zipfile.ZipFile(destination,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=7) as zip_file:
        for name,path in sources.items():
            body=path.read_bytes()
            info=zipfile.ZipInfo("work/"+name,(1980,1,1,0,0,0))
            info.external_attr=0o100644<<16
            zip_file.writestr(info,body,compress_type=zipfile.ZIP_DEFLATED,compresslevel=7)
            manifest[name]=hashlib.sha256(body).hexdigest()
    with zipfile.ZipFile(destination) as zip_file:
        assert zip_file.testzip() is None
        assert sorted(zip_file.namelist())==sorted("work/"+name for name in manifest)
    return {"archive":digest(destination),"files":manifest}

if __name__=="__main__":
    result=create(Path(sys.argv[1]),Path(sys.argv[2]))
    print(json.dumps(result,indent=2))
