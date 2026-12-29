- (void)startExport {
    if (movie) { movie.cancel=YES; return; }
    if (!file.length) { [self notice:@"Open a saved recording first"]; return; }
    playing=NO;
    NSSavePanel *panel=NSSavePanel.savePanel;
    panel.title=@"Export the trimmed replay";
    NSString *size=[doc[@"square"] boolValue] ? @"1080 × 1080" : @"1600 × 900";
    panel.message=[NSString stringWithFormat:@"%@  ·  60 fps  ·  Stereo  ·  Current camera track",size];
    panel.nameFieldStringValue=[file.lastPathComponent.stringByDeletingPathExtension stringByAppendingString:@".mp4"];
    if ([panel runModal]!=NSModalResponseOK) return;
    if (!eq(panel.URL.pathExtension.lowercaseString,@"mp4")) { [self notice:@"Save the clip with an .mp4 extension"]; return; }
    BFMovie *task=[BFMovie new];
    task.game=NSBundle.mainBundle.executableURL.path;
    task.recording=file;
    task.track=doc;
    task.destination=panel.URL.path;
    movie=task;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{ [task run]; });
}
