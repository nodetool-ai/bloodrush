// A Finder shortcut that opens the adjacent editable example even after
// the whole kit has been moved. The ordinary game opens on fighter select.
#import <Cocoa/Cocoa.h>

int main(int argc, const char **argv) {
    @autoreleasepool {
        NSURL *kit=NSBundle.mainBundle.bundleURL.URLByDeletingLastPathComponent;
        NSURL *game=[kit URLByAppendingPathComponent:@"Bloodfall.app"];
        NSURL *sample=[kit URLByAppendingPathComponent:@"Example/Wheel Throw.json"];
        NSArray *args=@[@"--replay",sample.path,@"--frame",@"46"];
        NSTask *task=[NSTask new];
        if (argc==3 && !strcmp(argv[1],"--capture")) {
            task.executableURL=[game URLByAppendingPathComponent:@"Contents/MacOS/Bloodfall"];
            task.arguments=[args arrayByAddingObjectsFromArray:@[@"--capture",@(argv[2])]];
        } else {
            task.executableURL=[NSURL fileURLWithPath:@"/usr/bin/open"];
            task.arguments=[@[@"-n",game.path,@"--args"] arrayByAddingObjectsFromArray:args];
        }
        if ([sample checkResourceIsReachableAndReturnError:nil] && [task launchAndReturnError:nil]) {
            [task waitUntilExit];
            if (!task.terminationStatus) return 0;
        }
        if (argc==1) {
            [NSApplication sharedApplication];
            NSAlert *alert=[NSAlert new];
            alert.messageText=@"Could not open the replay";
            alert.informativeText=@"Keep Bloodfall, Open Replay and the Example folder together in a writable folder.";
            [alert runModal];
        }
        return 1;
    }
}
