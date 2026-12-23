/* The macOS file dialog for the setup screen. Choosing a file here also gives
 * the app permission to read it, so no folder prompts follow. */
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "sdl2_setup.h"

bool setup_choose_rom(char *path, size_t capacity) {
    @autoreleasepool {
        NSOpenPanel *panel = [NSOpenPanel openPanel];
        panel.message = @"Select your EarthBound (USA) ROM";
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = NO;
        NSMutableArray<UTType *> *types = [NSMutableArray array];
        for (NSString *extension in @[ @"sfc", @"smc" ]) {
            UTType *type = [UTType typeWithFilenameExtension:extension];
            if (type)
                [types addObject:type];
        }
        panel.allowedContentTypes = types;
        if ([panel runModal] != NSModalResponseOK || !panel.URL)
            return false;
        return [panel.URL.path getFileSystemRepresentation:path maxLength:capacity];
    }
}
