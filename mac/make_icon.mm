#import <Cocoa/Cocoa.h>

// Generates a crisp 1024x1024 macOS rounded-squircle app icon PNG ("弈" emblem)
int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc < 2) return 1;
        NSString *outPath = [NSString stringWithUTF8String:argv[1]];
        const CGFloat S = 1024.0;

        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL
                          pixelsWide:(NSInteger)S
                          pixelsHigh:(NSInteger)S
                       bitsPerSample:8
                     samplesPerPixel:4
                            hasAlpha:YES
                            isPlanar:NO
                      colorSpaceName:NSCalibratedRGBColorSpace
                         bytesPerRow:0
                        bitsPerPixel:0];

        NSGraphicsContext *gctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:gctx];
        CGContextRef ctx = gctx.CGContext;

        // Clear transparent canvas
        CGContextClearRect(ctx, CGRectMake(0, 0, S, S));

        // Standard macOS icon padding (~100px margin on 1024 canvas, corner radius ~185)
        CGRect cardRect = CGRectInset(CGRectMake(0, 0, S, S), 92, 92);
        NSBezierPath *squircle = [NSBezierPath bezierPathWithRoundedRect:cardRect xRadius:188 yRadius:188];

        // Soft drop shadow
        CGContextSaveGState(ctx);
        NSShadow *drop = [[NSShadow alloc] init];
        drop.shadowOffset = NSMakeSize(0, -18);
        drop.shadowBlurRadius = 36;
        drop.shadowColor = [NSColor colorWithCalibratedWhite:0.0 alpha:0.42];
        [drop set];
        [[NSColor colorWithCalibratedRed:0.16 green:0.13 blue:0.10 alpha:1.0] setFill];
        [squircle fill];
        CGContextRestoreGState(ctx);

        // Clip to squircle for rich warm walnut & gold gradient interior
        CGContextSaveGState(ctx);
        [squircle addClip];

        NSGradient *bgGrad = [[NSGradient alloc]
            initWithStartingColor:[NSColor colorWithCalibratedRed:0.25 green:0.19 blue:0.13 alpha:1.0]
                      endingColor:[NSColor colorWithCalibratedRed:0.11 green:0.09 blue:0.07 alpha:1.0]];
        [bgGrad drawInBezierPath:squircle angle:-55.0];

        // Subtle wooden board grid behind medallion
        CGContextSetStrokeColorWithColor(ctx, [NSColor colorWithCalibratedRed:0.90 green:0.70 blue:0.35 alpha:0.12].CGColor);
        CGContextSetLineWidth(ctx, 3.0);
        for (int i = 1; i <= 7; ++i) {
            CGFloat pos = 92.0 + i * (840.0 / 8.0);
            CGContextMoveToPoint(ctx, 92, pos);
            CGContextAddLineToPoint(ctx, 932, pos);
            CGContextMoveToPoint(ctx, pos, 92);
            CGContextAddLineToPoint(ctx, pos, 932);
        }
        CGContextStrokePath(ctx);

        // Central carved wooden chess piece medallion
        CGFloat cx = S * 0.5, cy = S * 0.5;
        CGFloat R = 315.0;
        NSRect discRect = NSMakeRect(cx - R, cy - R, R * 2, R * 2);
        NSBezierPath *disc = [NSBezierPath bezierPathWithOvalInRect:discRect];

        CGContextSaveGState(ctx);
        NSShadow *discShadow = [[NSShadow alloc] init];
        discShadow.shadowOffset = NSMakeSize(0, -16);
        discShadow.shadowBlurRadius = 34;
        discShadow.shadowColor = [NSColor colorWithCalibratedWhite:0.0 alpha:0.58];
        [discShadow set];
        [[NSColor colorWithCalibratedRed:0.86 green:0.62 blue:0.24 alpha:1.0] setFill];
        [disc fill];
        CGContextRestoreGState(ctx);

        NSGradient *pieceGrad = [[NSGradient alloc] initWithColors:@[
            [NSColor colorWithCalibratedRed:0.99 green:0.94 blue:0.82 alpha:1.0],
            [NSColor colorWithCalibratedRed:0.93 green:0.78 blue:0.50 alpha:1.0],
            [NSColor colorWithCalibratedRed:0.78 green:0.54 blue:0.22 alpha:1.0]
        ]];
        [pieceGrad drawInBezierPath:disc relativeCenterPosition:NSMakePoint(-0.22, 0.25)];

        // Engraved inner crimson ring
        CGFloat rIn = R * 0.84;
        NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - rIn, cy - rIn, rIn * 2, rIn * 2)];
        ring.lineWidth = 14.0;
        [[NSColor colorWithCalibratedRed:0.71 green:0.16 blue:0.11 alpha:0.88] setStroke];
        [ring stroke];

        // Calligraphy character "弈"
        NSFont *font = [NSFont fontWithName:@"STKaiti" size:390.0];
        if (!font) font = [NSFont fontWithName:@"Songti SC" size:390.0];
        if (!font) font = [NSFont boldSystemFontOfSize:360.0];

        NSDictionary *attrs = @{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: [NSColor colorWithCalibratedRed:0.68 green:0.13 blue:0.09 alpha:1.0],
        };
        NSString *glyph = @"弈";
        NSSize gsize = [glyph sizeWithAttributes:attrs];
        [glyph drawAtPoint:NSMakePoint(cx - gsize.width / 2.0, cy - gsize.height / 2.0 + 44.0)
            withAttributes:attrs];

        CGContextRestoreGState(ctx);

        // Outer gold bevel rim on squircle
        squircle.lineWidth = 10.0;
        [[NSColor colorWithCalibratedRed:0.92 green:0.73 blue:0.38 alpha:0.55] setStroke];
        [squircle stroke];

        [NSGraphicsContext restoreGraphicsState];

        NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        if (![png writeToFile:outPath atomically:YES]) return 2;
        return 0;
    }
}
