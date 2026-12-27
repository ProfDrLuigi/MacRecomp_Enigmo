#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>

static NSString *const remote = @"https://github.com/ProfDrLuigi/MacRecomp_Enigmo.git";

static NSString *digest(NSURL *file) {
    NSData *data = [NSData dataWithContentsOfURL:file options:NSDataReadingMappedIfSafe error:nil];
    if (!data || data.length > UINT32_MAX)
        return nil;
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, hash);
    NSMutableString *hex = [NSMutableString stringWithCapacity:64];
    for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++)
        [hex appendFormat:@"%02x", hash[i]];
    return hex;
}

static BOOL verified(NSURL *work, NSDictionary *files) {
    if (!files.count)
        return NO;
    for (NSString *name in files) {
        NSURL *url = [work URLByAppendingPathComponent:name];
        if (![digest(url) isEqualToString:files[name]])
            return NO;
    }
    return YES;
}

static BOOL execute(NSString *binary, NSArray *args, NSURL *output) {
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:binary];
    task.arguments = args;
    NSMutableDictionary *env = NSProcessInfo.processInfo.environment.mutableCopy;
    env[@"GIT_TERMINAL_PROMPT"] = @"0";
    task.environment = env;
    task.standardInput = NSFileHandle.fileHandleWithNullDevice;
    task.standardError = NSFileHandle.fileHandleWithNullDevice;
    NSFileHandle *handle = nil;
    if (output) {
        [NSFileManager.defaultManager createFileAtPath:output.path contents:nil attributes:nil];
        handle = [NSFileHandle fileHandleForWritingAtPath:output.path];
        if (!handle)
            return NO;
    }
    task.standardOutput = handle ?: NSFileHandle.fileHandleWithNullDevice;
    NSError *error;
    BOOL launched = [task launchAndReturnError:&error];
    if (launched)
        [task waitUntilExit];
    [handle closeFile];
    return launched && task.terminationStatus == 0;
}

static BOOL fetch(NSURL *staging, NSURL *archive) {
    NSURL *clone = [staging URLByAppendingPathComponent:@"repository"];
    if (!execute(
            @"/usr/bin/git",
            @[
                @"clone", @"--quiet", @"--depth=1", @"--no-checkout", @"--branch", @"main", remote, clone.path
            ],
            nil))
        return NO;
    return execute(@"/usr/bin/git", @[ @"-C", clone.path, @"show", @"HEAD:work.zip" ], archive);
}

static NSString *install(NSURL *profile, NSURL *manual) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSURL *manifestURL = [NSBundle.mainBundle URLForResource:@"work" withExtension:@"json"];
    NSData *json = [NSData dataWithContentsOfURL:manifestURL];
    NSDictionary *manifest = json ? [NSJSONSerialization JSONObjectWithData:json options:0 error:nil] : nil;
    NSDictionary *files = manifest[@"files"];
    NSURL *work = [profile URLByAppendingPathComponent:@"work" isDirectory:YES];
    if (verified(work, files))
        return nil;
    NSURL *tmp =
        [profile URLByAppendingPathComponent:[@".install-" stringByAppendingString:NSUUID.UUID.UUIDString]
                                 isDirectory:YES];
    if (![fm createDirectoryAtURL:tmp
            withIntermediateDirectories:NO
                             attributes:@{
                                 NSFilePosixPermissions : @0700
                             }
                                  error:nil])
        return @"directory";
    NSString *failure = nil;
    @try {
        NSURL *archive = [tmp URLByAppendingPathComponent:@"work.zip"];
        if (manual) {
            if (![fm copyItemAtURL:manual toURL:archive error:nil])
                return @"copy";
        } else if (!fetch(tmp, archive))
            return @"network";
        if (![digest(archive) isEqualToString:manifest[@"archive"]])
            return @"checksum";
        if (!execute(@"/usr/bin/ditto", @[ @"-x", @"-k", archive.path, tmp.path ], nil))
            return @"unpack";
        NSURL *unpacked = [tmp URLByAppendingPathComponent:@"work" isDirectory:YES];
        if (!verified(unpacked, files))
            return @"checksum";
        if ([fm fileExistsAtPath:work.path]) {
            if (![fm replaceItemAtURL:work
                        withItemAtURL:unpacked
                       backupItemName:nil
                              options:0
                     resultingItemURL:nil
                                error:nil])
                failure = @"directory";
        } else if (![fm moveItemAtURL:unpacked toURL:work error:nil])
            failure = @"directory";
        return failure;
    } @finally {
        [fm removeItemAtURL:tmp error:nil];
    }
}
