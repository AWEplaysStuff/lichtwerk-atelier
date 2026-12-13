#pragma once
#include "Paint.h"
namespace atelier {
inline int detect(LW::Movie &m) {
  auto fmt=(__bridge CMFormatDescriptionRef)m.track.formatDescriptions.firstObject;
  if (!fmt) return 2;
  auto prim=CMFormatDescriptionGetExtension(fmt,kCMFormatDescriptionExtension_ColorPrimaries);
  auto transfer=CMFormatDescriptionGetExtension(fmt,kCMFormatDescriptionExtension_TransferFunction);
  // This is a camera-specific heuristic. A 10-bit SDR export is also 10-bit.
  return prim && CFEqual(prim,kCMFormatDescriptionColorPrimaries_ITU_R_2020) &&
         transfer && CFEqual(transfer,kCMFormatDescriptionTransferFunction_ITU_R_709_2) ? 0:2;
}
inline NSDictionary *serialize(Edit edit,double time) {
  NSMutableArray *values=[NSMutableArray array];
  for(float x:edit.v)[values addObject:@(x)];
  return @{@"engine":@13,@"file":catalog[edit.look][@"file"],@"mode":@(edit.mode),@"v":values,
           @"time":@(time),@"photo":edit.photoName?:@"",
           @"fit":edit.fit.active?@(edit.fit.encode().c_str()):@""};
}
inline bool restore(NSDictionary *d,Edit &edit,double &time) {
  if(![d isKindOfClass:NSDictionary.class] || ![d[@"v"] isKindOfClass:NSArray.class] ||
     ![d[@"fit"] isKindOfClass:NSString.class] || ![d[@"photo"] isKindOfClass:NSString.class])return false;
  auto id=[[catalog valueForKey:@"file"] indexOfObject:d[@"file"]?:@""];
  if(id>=catalog.count)return false;
  edit=Edit();edit.choose((int)id);
  bool legacy=[d[@"engine"] intValue]<13;
  edit.mode=clamp([d[@"mode"] intValue],0,2);
  time=max(0.,[d[@"time"] doubleValue]);
  edit.fit.decode([d[@"fit"] UTF8String]);
  edit.photoName=d[@"photo"];
  for(int i=0;i<min(int([d[@"v"] count]),int(Dials));i++){
    float x=[d[@"v"][i] floatValue];
    if(legacy){
      // Earlier formats had no changed flags. Upgrade only exact old defaults.
      float old=controls[i].initial;
      if(i==Skin)old=55;
      if(i==Depth)old=38;
      if(i==HaloCut)old=70;
      if(i==GrainScale)old=1;
      if(i==Glow||i==Dust||i==Edges){
        S field=i==Glow?@"glow":i==Dust?@"grain":@"vignette";
        old=roundf([catalog[id][field] floatValue]*80);
      }
      if(x==old)continue;
    }
    if(isfinite(x))edit.v[i]=clamp(x,controls[i].low,controls[i].high);
  }
  return true;
}
inline NSString *entryKey(NSURL *url){
  auto attrs=[NSFileManager.defaultManager attributesOfItemAtPath:url.path error:nil];
  return [NSString stringWithFormat:@"Edit.1.%@.%@.%.3f",url.path,attrs[NSFileSize],
                      [attrs[NSFileModificationDate] timeIntervalSince1970]];
}
inline NSArray<NSURL *> *expandFiles(NSArray<NSURL *> *urls) {
  NSMutableOrderedSet *files=[NSMutableOrderedSet orderedSet];
  NSSet *types=[NSSet setWithArray:@[@"mp4",@"mov",@"m4v",@"dng",@"jpg",@"jpeg",@"heic",@"heif",@"tif",@"tiff",@"png",
    @"cr2",@"cr3",@"nef",@"arw",@"raf",@"orf",@"rw2",@"pef",@"srw",@"3fr",@"iiq"]];
  for(NSURL *u in urls){
    NSNumber *dir=nil;
    [u getResourceValue:&dir forKey:NSURLIsDirectoryKey error:nil];
    if(dir.boolValue) {
      auto list=[NSFileManager.defaultManager enumeratorAtURL:u includingPropertiesForKeys:nil
        options:NSDirectoryEnumerationSkipsHiddenFiles|NSDirectoryEnumerationSkipsPackageDescendants errorHandler:nil];
      NSMutableArray *batch=[NSMutableArray array];
      for(NSURL *child in list)
        if([types containsObject:child.pathExtension.lowercaseString])[batch addObject:child];
      [batch sortUsingComparator:^(NSURL *a,NSURL *b){return [a.path localizedStandardCompare:b.path];}];
      [files addObjectsFromArray:batch];
    }else if([types containsObject:u.pathExtension.lowercaseString]) [files addObject:u];
  }
  return files.array;
}
inline void pasteEdit(Edit &dst,const Edit &src) {
  int mode=dst.mode;
  float raw[Dials-RawTemp];std::copy(dst.v+RawTemp,dst.v+Dials,raw);
  dst=src;dst.mode=mode;dst.fit=Fit();dst.photoName=nil;
  std::copy(raw,raw+Dials-RawTemp,dst.v+RawTemp);  // white balance and noise belong to each photo
}
}
