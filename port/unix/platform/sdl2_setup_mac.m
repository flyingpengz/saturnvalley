/* The macOS file dialogs for the setup screen and for saves. Choosing a file here also gives
 * the app permission to read it, so no folder prompts follow. */
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "sdl2_setup.h"

static NSArray<UTType *> *types_for(NSArray<NSString *> *extensions) {
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    for (NSString *extension in extensions) {
        UTType *type = [UTType typeWithFilenameExtension:extension];
        if (type)
            [types addObject:type];
    }
    return types;
}

/* NSOpenPanel is a kind of NSSavePanel. The game's window gets the keyboard back. */
static bool run_panel(NSSavePanel *panel, NSArray<NSString *> *extensions, char *path, size_t capacity) {
    NSWindow *game = NSApp.keyWindow;
    panel.allowedContentTypes = types_for(extensions);
    const bool ok = [panel runModal] == NSModalResponseOK && panel.URL;
    [game makeKeyAndOrderFront:nil];
    return ok && [panel.URL.path getFileSystemRepresentation:path maxLength:capacity];
}

static bool open_file(NSString *message, NSArray<NSString *> *extensions, char *path, size_t capacity) {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.message = message;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    return run_panel(panel, extensions, path, capacity);
}

bool setup_choose_rom(char *path, size_t capacity) {
    @autoreleasepool {
        return open_file(@"Select your EarthBound (USA) ROM", @[ @"sfc", @"smc", @"zip" ], path, capacity);
    }
}

bool setup_choose_import(char *path, size_t capacity) {
    @autoreleasepool {
        return open_file(@"Select the save to import", @[ @"srm" ], path, capacity);
    }
}

bool setup_choose_export(char *path, size_t capacity) {
    @autoreleasepool {
        NSSavePanel *panel = [NSSavePanel savePanel];
        panel.message = @"Export save";
        panel.nameFieldStringValue = @(path);
        return run_panel(panel, @[ @"srm" ], path, capacity);
    }
}
