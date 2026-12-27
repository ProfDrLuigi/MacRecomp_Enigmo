#import <AppKit/AppKit.h>
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 2)
            return 1;
        NSBitmapImageRep *bmp = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                        pixelsWide:1024
                                                                        pixelsHigh:1024
                                                                     bitsPerSample:8
                                                                   samplesPerPixel:4
                                                                          hasAlpha:YES
                                                                          isPlanar:NO
                                                                    colorSpaceName:NSCalibratedRGBColorSpace
                                                                       bytesPerRow:0
                                                                      bitsPerPixel:0];
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:bmp];
        [NSGraphicsContext setCurrentContext:ctx];
        NSBezierPath *tile = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(70, 70, 884, 884)
                                                             xRadius:206
                                                             yRadius:206];
        NSGradient *bg = [[NSGradient alloc]
            initWithStartingColor:[NSColor colorWithSRGBRed:.04 green:.19 blue:.28 alpha:1]
                      endingColor:[NSColor colorWithSRGBRed:.08 green:.54 blue:.65 alpha:1]];
        [bg drawInBezierPath:tile angle:80];
        [NSGraphicsContext saveGraphicsState];
        [tile addClip];
        NSBezierPath *drop = [NSBezierPath bezierPath];
        [drop moveToPoint:NSMakePoint(512, 837)];
        [drop curveToPoint:NSMakePoint(310, 489)
             controlPoint1:NSMakePoint(470, 725)
             controlPoint2:NSMakePoint(310, 615)];
        [drop curveToPoint:NSMakePoint(714, 489)
             controlPoint1:NSMakePoint(310, 205)
             controlPoint2:NSMakePoint(714, 205)];
        [drop curveToPoint:NSMakePoint(512, 837)
             controlPoint1:NSMakePoint(714, 615)
             controlPoint2:NSMakePoint(556, 725)];
        [drop closePath];
        NSGradient *liquid = [[NSGradient alloc]
            initWithStartingColor:[NSColor colorWithSRGBRed:.08 green:.54 blue:.96 alpha:1]
                      endingColor:[NSColor colorWithSRGBRed:.81 green:1 blue:1 alpha:1]];
        [liquid drawInBezierPath:drop angle:105];
        [[NSColor colorWithWhite:1 alpha:.86] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(370, 470, 72, 112)] fill];
        NSBezierPath *platform = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(219, 201, 586, 90)
                                                                 xRadius:45
                                                                 yRadius:45];
        NSGradient *gold = [[NSGradient alloc]
            initWithStartingColor:[NSColor colorWithSRGBRed:.89 green:.43 blue:.05 alpha:1]
                      endingColor:[NSColor colorWithSRGBRed:1 green:.86 blue:.53 alpha:1]];
        [gold drawInBezierPath:platform angle:90];
        [NSGraphicsContext restoreGraphicsState];
        return [[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[1])
                                                                                       atomically:YES]
                   ? 0
                   : 1;
    }
}
