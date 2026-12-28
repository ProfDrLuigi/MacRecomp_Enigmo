#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>

// Pin the archive to the revision that matches the bundled work.json.
static NSString *const archiveURL =
    @"https://raw.githubusercontent.com/ProfDrLuigi/MacRecomp_Enigmo/"
    @"9906fd0a54954eb28815aff7699bdb14fd3a7ae9/work.zip";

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

static BOOL execute(NSString *binary, NSArray *args) {
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:binary];
    task.arguments = args;
    task.standardInput = NSFileHandle.fileHandleWithNullDevice;
    task.standardError = NSFileHandle.fileHandleWithNullDevice;
    task.standardOutput = NSFileHandle.fileHandleWithNullDevice;
    if (![task launchAndReturnError:nil])
        return NO;
    [task waitUntilExit];
    return task.terminationStatus == 0;
}

static BOOL fetch(NSURL *archive) {
    return execute(@"/usr/bin/curl", @[
        @"--disable", @"--fail", @"--silent", @"--location",
        @"--proto", @"=https", @"--proto-redir", @"=https",
        @"--connect-timeout", @"15", @"--max-time", @"120",
        @"--max-filesize", @"33554432", @"--output", archive.path, archiveURL
    ]);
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
        } else if (!fetch(archive))
            return @"network";
        if (![digest(archive) isEqualToString:manifest[@"archive"]])
            return @"checksum";
        if (!execute(@"/usr/bin/ditto", @[ @"-x", @"-k", archive.path, tmp.path ]))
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
