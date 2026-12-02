// macOS (ADR-30): what the general pasteboard holds, for the terminal's paste: copied files
// (Finder), text, or an image (a screenshot, an image copied in a browser or Preview).
#import <AppKit/AppKit.h>

#include "agentdesk/ui/clipboard.hpp"

namespace agentdesk::ui {

ClipboardContent read_clipboard() {
    ClipboardContent out;
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[ [NSURL class] ]
                                                  options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
        for (NSURL* url in urls) {
            if (url.fileURL && url.path != nil)
                out.files.emplace_back(url.path.UTF8String);
        }
        NSString* text = [pb stringForType:NSPasteboardTypeString];
        if (text == nil) {
            // Rich text only (some editors): paste its plain text.
            for (NSPasteboardType type in @[ NSPasteboardTypeRTF, NSPasteboardTypeRTFD ]) {
                NSData* data = [pb dataForType:type];
                if (data == nil)
                    continue;
                NSAttributedString* rich = [[[NSAttributedString alloc] initWithData:data
                                                                             options:@{}
                                                                  documentAttributes:nil
                                                                               error:nil] autorelease];
                if (rich != nil) {
                    text = rich.string;
                    break;
                }
            }
        }
        if (text != nil)
            out.text = std::string(text.UTF8String != nullptr ? text.UTF8String : "");
        // PNG, TIFF, JPEG, HEIC, GIF, PDF: anything NSImage can read.
        out.image = [NSImage canInitWithPasteboard:pb];
    }
    return out;
}

bool save_clipboard_image(const std::filesystem::path& file) {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        NSData* png = [pb dataForType:NSPasteboardTypePNG];
        if (png == nil) {
            NSImage* image = [[[NSImage alloc] initWithPasteboard:pb] autorelease];
            if (image == nil)
                return false;
            CGImageRef cg = [image CGImageForProposedRect:nullptr context:nil hints:nil];
            if (cg == nullptr)
                return false;
            NSBitmapImageRep* rep = [[[NSBitmapImageRep alloc] initWithCGImage:cg] autorelease];
            png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        }
        if (png == nil)
            return false;
        NSString* path = [NSString stringWithUTF8String:file.c_str()];
        return path != nil && [png writeToFile:path atomically:YES];
    }
}

}  // namespace agentdesk::ui
