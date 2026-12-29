// Re-render a snapshot in a child process. The editor remains responsive
// while AVFoundation writes a clean 60 Hz H.264 movie with stereo AAC.
@interface BFMovie : NSObject
@property(atomic) NSInteger progress;
@property(atomic) BOOL cancel;
@property(atomic,copy) NSString *message;
@property(nonatomic,copy) NSString *game;
@property(nonatomic,copy) NSString *recording;
@property(nonatomic,copy) NSString *destination;
@property(nonatomic,copy) NSDictionary *track;
- (void)run;
@end

static BOOL appendAudio(AVAssetWriterInput *input, CMAudioFormatDescriptionRef fmt,
                        const uint8_t *pcm, NSInteger tick) {
    CMBlockBufferRef block=NULL;
    CMSampleBufferRef samples=NULL;
    size_t bytes=800*4;
    OSStatus err=CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault,NULL,bytes,kCFAllocatorDefault,
                                                    NULL,0,bytes,0,&block);
    if (!err) err=CMBlockBufferReplaceDataBytes(pcm,block,0,bytes);
    CMSampleTimingInfo timing={CMTimeMake(1,48000),CMTimeMake(tick*800,48000),kCMTimeInvalid};
    size_t size=4;
    if (!err) err=CMSampleBufferCreateReady(kCFAllocatorDefault,block,fmt,800,1,&timing,1,&size,&samples);
    BOOL ok=!err && [input appendSampleBuffer:samples];
    if (samples) CFRelease(samples);
    if (block) CFRelease(block);
    return ok;
}
static BOOL readFrame(int fd, CVPixelBufferRef image) {
    if (CVPixelBufferLockBaseAddress(image,0)!=kCVReturnSuccess) return NO;
    size_t row=CVPixelBufferGetBytesPerRow(image), width=CVPixelBufferGetWidth(image)*4;
    size_t height=CVPixelBufferGetHeight(image);
    uint8_t *base=CVPixelBufferGetBaseAddress(image);
    NSUInteger n=row==width?1:height;
    BOOL ok=YES;
    for (NSUInteger i=0;i<n && ok;i++) {
        size_t remain=width*(height/n);
        uint8_t *p=base+i*row;
        while (remain) {
            ssize_t got=read(fd,p,remain);
            if (got<0 && errno==EINTR) continue;
            if (got<=0) { ok=NO; break; }
            remain-=got; p+=got;
        }
    }
    CVPixelBufferUnlockBaseAddress(image,0);
    return ok;
}
@implementation BFMovie
- (BOOL)encode:(NSURL *)url pcm:(NSData *)sound pipe:(int)fd count:(NSInteger)n {
    NSError *error=nil;
    AVAssetWriter *writer=[[AVAssetWriter alloc] initWithURL:url fileType:AVFileTypeMPEG4 error:&error];
    if (!writer) { self.message=error.localizedDescription; return NO; }
    writer.shouldOptimizeForNetworkUse=YES;
    BOOL square=[self.track[@"square"] boolValue];
    NSNumber *width=square ? @1080 : @1600, *height=square ? @1080 : @900;
    AVAssetWriterInput *picture=[AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:@{
        AVVideoCodecKey:AVVideoCodecTypeH264,AVVideoWidthKey:width,AVVideoHeightKey:height,
        AVVideoColorPropertiesKey:@{AVVideoColorPrimariesKey:AVVideoColorPrimaries_ITU_R_709_2,
            AVVideoTransferFunctionKey:AVVideoTransferFunction_ITU_R_709_2,AVVideoYCbCrMatrixKey:AVVideoYCbCrMatrix_ITU_R_709_2},
        AVVideoCompressionPropertiesKey:@{AVVideoAverageBitRateKey:@20000000,AVVideoExpectedSourceFrameRateKey:@60,
            AVVideoMaxKeyFrameIntervalKey:@60,AVVideoAllowFrameReorderingKey:@NO}}];
    AVAssetWriterInput *audio=[AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:@{
        AVFormatIDKey:@(kAudioFormatMPEG4AAC),AVSampleRateKey:@48000,AVNumberOfChannelsKey:@2,AVEncoderBitRateKey:@192000}];
    AVAssetWriterInputPixelBufferAdaptor *images=[AVAssetWriterInputPixelBufferAdaptor
        assetWriterInputPixelBufferAdaptorWithAssetWriterInput:picture
        sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_32BGRA),
            (id)kCVPixelBufferWidthKey:width,(id)kCVPixelBufferHeightKey:height,(id)kCVPixelBufferIOSurfacePropertiesKey:@{}}];
    if (![writer canAddInput:picture] || ![writer canAddInput:audio]) return NO;
    [writer addInput:picture]; [writer addInput:audio];
    if (![writer startWriting]) return NO;
    [writer startSessionAtSourceTime:kCMTimeZero];
    AudioStreamBasicDescription fmt={48000,kAudioFormatLinearPCM,kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked,4,1,4,2,16,0};
    CMAudioFormatDescriptionRef desc=NULL;
    BOOL ok=CMAudioFormatDescriptionCreate(kCFAllocatorDefault,&fmt,0,NULL,0,NULL,NULL,&desc)==0;
    // The encoder applies back pressure independently to sound and
    // picture. Waiting for both inputs at once can deadlock on a chunk
    // boundary, especially with high-motion footage after the first GOP.
    NSInteger videoTick=0,audioTick=0;
    double deadline=CACurrentMediaTime()+20;
    while ((videoTick<n || audioTick<n) && ok && !self.cancel) @autoreleasepool {
        if (writer.status!=AVAssetWriterStatusWriting) { ok=NO; break; }
        BOOL pictureReady=videoTick<n && picture.readyForMoreMediaData;
        BOOL soundReady=audioTick<n && audio.readyForMoreMediaData;
        if (!pictureReady && !soundReady) {
            if (CACurrentMediaTime()>deadline) {
                self.message=@"The video encoder stopped accepting frames.";
                ok=NO; break;
            }
            [NSThread sleepForTimeInterval:.002];
            continue;
        }
        if (pictureReady && (!soundReady || videoTick<=audioTick)) {
            CVPixelBufferRef pixel=NULL;
            if (!images.pixelBufferPool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault,images.pixelBufferPool,&pixel)) {
                self.message=@"Could not allocate a video frame.";
                ok=NO; break;
            }
            ok=readFrame(fd,pixel);
            if (!ok) self.message=@"Replay rendering stopped before the end of the clip.";
            if (ok) ok=[images appendPixelBuffer:pixel withPresentationTime:CMTimeMake(videoTick,60)];
            CVPixelBufferRelease(pixel);
            if (ok && ++videoTick==n) [picture markAsFinished];
        } else {
            ok=appendAudio(audio,desc,(const uint8_t *)sound.bytes+44+audioTick*3200,audioTick);
            if (ok && ++audioTick==n) [audio markAsFinished];
        }
        self.progress=MIN(videoTick,audioTick)*99/n;
        deadline=CACurrentMediaTime()+20;
    }
    if (desc) CFRelease(desc);
    if (ok && !self.cancel) {
        [writer endSessionAtSourceTime:CMTimeMake(n,60)];
        dispatch_semaphore_t done=dispatch_semaphore_create(0);
        [writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
        dispatch_semaphore_wait(done,DISPATCH_TIME_FOREVER);
        ok=writer.status==AVAssetWriterStatusCompleted;
    } else [writer cancelWriting];
    if (writer.error) self.message=writer.error.localizedDescription;
    return ok && !self.cancel;
}
- (BOOL)render:(NSString *)dir {
    NSFileManager *fm=NSFileManager.defaultManager;
    NSString *copy=[dir stringByAppendingPathComponent:@"Take.json"], *wav=[dir stringByAppendingPathComponent:@"Mix.wav"];
    NSString *out=[dir stringByAppendingPathComponent:@"Clip.mp4"];
    if (![fm copyItemAtPath:self.recording toPath:copy error:nil] ||
        ![jsonBytes(self.track) writeToFile:[copy stringByAppendingString:@".edit.json"] atomically:YES]) return NO;
    NSInteger start=[self.track[@"in"] integerValue], n=[self.track[@"out"] integerValue]-start+1;
    NSArray *args=@[@"--replay",copy,@"--frame",[@(start) stringValue],@"--ticks",[@(n) stringValue]];
    NSTask *mix=[NSTask new]; mix.executableURL=[NSURL fileURLWithPath:self.game];
    mix.arguments=[args arrayByAddingObjectsFromArray:@[@"--headless",@"--wav",wav]];
    if (![mix launchAndReturnError:nil]) return NO;
    [mix waitUntilExit];
    if (mix.terminationStatus || self.cancel) return NO;
    NSData *sound=[NSData dataWithContentsOfFile:wav options:NSDataReadingMappedIfSafe error:nil];
    if (sound.length!=n*3200+44) return NO;
    NSTask *frames=[NSTask new]; frames.executableURL=mix.executableURL;
    frames.arguments=[args arrayByAddingObjectsFromArray:@[@"--clean",@"--capture",@"-"]];
    if ([self.track[@"square"] boolValue]) frames.arguments=[frames.arguments arrayByAddingObject:@"--square"];
    NSPipe *pipe=[NSPipe pipe]; frames.standardOutput=pipe;
    if (![frames launchAndReturnError:nil]) return NO;
    BOOL ok=[self encode:[NSURL fileURLWithPath:out] pcm:sound pipe:pipe.fileHandleForReading.fileDescriptor count:n];
    [pipe.fileHandleForReading closeFile];
    if (!ok && frames.running) [frames terminate];
    [frames waitUntilExit];
    if (!ok || self.cancel || frames.terminationStatus) return NO;
    // Stage alongside the requested output so replacement is atomic even
    // when the user chose an external volume in the save panel.
    NSString *stage=[self.destination.stringByDeletingLastPathComponent stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    if (![fm copyItemAtPath:out toPath:stage error:nil]) return NO;
    if (rename(stage.fileSystemRepresentation,self.destination.fileSystemRepresentation)) {
        [fm removeItemAtPath:stage error:nil]; return NO;
    }
    return YES;
}
- (void)run {
    @autoreleasepool {
        NSString *dir=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
        NSFileManager *fm=NSFileManager.defaultManager;
        BOOL ok=NO;
        @try {
            if ([fm createDirectoryAtPath:dir withIntermediateDirectories:NO attributes:nil error:nil]) ok=[self render:dir];
        } @catch (NSException *exception) { self.message=exception.reason; }
        @finally { [fm removeItemAtPath:dir error:nil]; }
        if (!self.message.length) self.message=ok?@"Clip exported":self.cancel?@"Export cancelled":@"Export failed. Check free space and destination.";
        self.progress=ok?100:-1;
    }
}
@end
