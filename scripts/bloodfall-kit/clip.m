// Reuse the game's native Export clip job offscreen for the example.
#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/QuartzCore.h>
static NSData *jsonBytes(id value) {
    return [NSJSONSerialization dataWithJSONObject:value options:NSJSONWritingSortedKeys error:nil];
}
#include "../../examples/bloodfall/studio_movie.inc"
int main(int argc,char *argv[]) {
    @autoreleasepool {
        if (argc!=4) return 1;
        BFMovie *movie=[BFMovie new];
        movie.game=@(argv[1]); movie.recording=@(argv[2]); movie.destination=@(argv[3]);
        NSString *file=[movie.recording stringByAppendingString:@".edit.json"];
        NSData *track=[NSData dataWithContentsOfFile:file];
        NSMutableDictionary *edit=[NSJSONSerialization JSONObjectWithData:track options:NSJSONReadingMutableContainers error:nil];
        edit[@"square"]=@YES;
        movie.track=edit;
        [movie run];
        if (movie.progress!=100) NSLog(@"%@",movie.message);
        return movie.progress!=100;
    }
}
