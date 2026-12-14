#pragma once
#include "../src/movie.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <functional>
#include <deque>
#import <Metal/Metal.h>
#import <VideoToolbox/VideoToolbox.h>
namespace atelier {
using Render = std::function<Frame(const Preview &)>;
using Progress = std::function<bool(double)>;
// Renders one decoded frame straight into an encoder buffer and returns the
// committed GPU work, or nil. See Develop.h.
using Encode = std::function<id<MTLCommandBuffer>(CVPixelBufferRef in,CVPixelBufferRef out,int time)>;

// Equivalent to the preview's YUV conversion, but consuming exactly one
// sequential sample. Seeking by nominal FPS would drop variable-rate frames.
inline shared_ptr<Preview> unpack(LW::Movie &m, CMSampleBufferRef s) {
    auto track = m.track;
    bool full = m.full;
    double fps = m.fps;
    double last = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(s))-m.start;
    auto buf = CMSampleBufferGetImageBuffer(s);
    auto p = make_shared<Preview>();
    if (!buf || CVPixelBufferGetPlaneCount(buf) != 2 ||
        CVPixelBufferLockBaseAddress(buf, kCVPixelBufferLock_ReadOnly)) {
      return {};
    }
    int w = CVPixelBufferGetWidth(buf), h = CVPixelBufferGetHeight(buf);
    auto matrix =
        CVBufferGetAttachment(buf, kCVImageBufferYCbCrMatrixKey, nullptr);
    bool wide = matrix && CFEqual(matrix, kCVImageBufferYCbCrMatrix_ITU_R_2020);
    bool sd = matrix && CFEqual(matrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4);
    float kr = wide ? .2627f
               : sd ? .299f
                    : .2126f,
          kb = wide ? .0593f
               : sd ? .114f
                    : .0722f;
    auto y = (const uint16_t *)CVPixelBufferGetBaseAddressOfPlane(buf, 0),
         uv = (const uint16_t *)CVPixelBufferGetBaseAddressOfPlane(buf, 1);
    int dy = CVPixelBufferGetBytesPerRowOfPlane(buf, 0) / 2,
        du = CVPixelBufferGetBytesPerRowOfPlane(buf, 1) / 2;
    auto t = track.preferredTransform;
    bool swapAxes = fabs(t.b) > .5;
    p->w = swapAxes ? h : w;
    p->h = swapAxes ? w : h;
    p->time = round(last * fps);
    p->pixels.resize(size_t(w) * h);
    float scaleY = 1.f / (64 * (full ? 1023 : 876)),
          scaleC = 1.f / (64 * (full ? 1023 : 896)), black = full ? 0 : 4096;
    parallel(h, [&](int j) {
      auto l = y + dy * j, ch = uv + du * (j / 2);
      for (int i = 0; i < w; i++) {
        float Y = (l[i] - black) * scaleY, U = (ch[i & ~1] - 32768) * scaleC,
              V = (ch[i | 1] - 32768) * scaleC;
        float R = Y + 2 * (1 - kr) * V, B = Y + 2 * (1 - kb) * U,
              G = (Y - kr * R - kb * B) / (1 - kr - kb);
        int x =
            swapAxes ? (t.c < 0 ? h - 1 - j : j) : (t.a < 0 ? w - 1 - i : i);
        int row =
            swapAxes ? (t.b < 0 ? w - 1 - i : i) : (t.d < 0 ? h - 1 - j : j);
        p->pixels[row * p->w + x] = m.hdrTransfer?hdr::decode(C{R,G,B},m.hdrTransfer):C{R,G,B};
      }
    });
    CVPixelBufferUnlockBaseAddress(buf, kCVPixelBufferLock_ReadOnly);
    return p;
}

inline bool pack(const Frame &f, CVPixelBufferRef buf,int w,int h,int hdrOutput=0,bool cameraLift=false) {
  if (!buf || f.size()!=size_t(w)*h || CVPixelBufferLockBaseAddress(buf,0)) return false;
  auto luma = (uint16_t *)CVPixelBufferGetBaseAddressOfPlane(buf,0);
  auto uv = (uint16_t *)CVPixelBufferGetBaseAddressOfPlane(buf,1);
  auto ys = CVPixelBufferGetBytesPerRowOfPlane(buf,0)/2;
  auto cs = CVPixelBufferGetBytesPerRowOfPlane(buf,1)/2;
  parallel(h/2,[&](int row){
    int y=row*2;
    for (int x=0;x<w;x+=2) {
      C mean={};
      for (int j=0;j<2;j++) {
        for (int i=0;i<2;i++) {
          C c=limit(f[(y+j)*w+x+i]);
          if(hdrOutput)c=hdr::encode(c,hdrOutput==2,cameraLift);
          mean+=c*.25f;
          luma[(y+j)*ys+x+i]=int(64.5f+876*(hdrOutput?hdr::luma(c):yof(c)))<<6;
        }
      }
      float Y=hdrOutput?hdr::luma(mean):yof(mean);
      uv[row*cs+x]=int(512.5f+448*(mean.b-Y)/(hdrOutput?.9407f:.9278f))<<6;
      uv[row*cs+x+1]=int(512.5f+448*(mean.r-Y)/(hdrOutput?.7373f:.7874f))<<6;
    }
  });
  CVPixelBufferUnlockBaseAddress(buf,0);
  return true;
}

struct Scratch {
  NSURL *url;
  ~Scratch() { if(url) [NSFileManager.defaultManager removeItemAtURL:url error:nil]; }
};
inline NSString *reason(NSError *e, NSString *fallback) {
  return e ? [NSString stringWithFormat:@"%@  %@ (%ld)",fallback,e.localizedDescription,
                        (long)e.code] : fallback;
}
// Apple's MP4 has three compatible-brand slots. Reuse mp41 only if the
// encoded track actually carries a Dolby Vision 8.4 configuration.
inline bool cameraBrand(NSURL *url){
  auto track=[[AVURLAsset URLAssetWithURL:url options:nil] tracksWithMediaType:AVMediaTypeVideo].firstObject;
  auto desc=(__bridge CMFormatDescriptionRef)track.formatDescriptions.firstObject;
  if(!desc)return false;
  NSDictionary *atoms=(__bridge NSDictionary *)CMFormatDescriptionGetExtension(desc,kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms);
  NSData *config=atoms[@"dvvC"];
  if(config.length<5)return true;
  auto d=(const uint8_t *)config.bytes;
  if((d[2]>>1)!=8 || (d[3]&5)!=5 || (d[4]>>4)!=4)return true;
  auto file=[NSFileHandle fileHandleForUpdatingURL:url error:nil];
  NSData *header=[file readDataUpToLength:28 error:nil];
  if(header.length!=28)return false;
  auto h=(const char *)header.bytes;
  if(memcmp(h,"\0\0\0\034ftypmp42",12)||memcmp(h+16,"isommp41mp42",12))return true;
  return [file seekToOffset:20 error:nil] && [file writeData:[NSData dataWithBytes:"mp42dby1" length:8] error:nil] && [file closeAndReturnError:nil];
}
// Run off the main thread. Source and target must be different, and target
// must be new. Only publish the temporary file after successful finalization.
inline NSString *writeMovie(NSURL *source, NSURL *target, Render render, Progress progress, Encode gpu=nullptr, LW::Movie *prepared=nullptr,int hdrOutput=0) {
  @autoreleasepool {
    NSFileManager *fm=NSFileManager.defaultManager;
    if (!target.isFileURL || [fm fileExistsAtPath:target.path])
      return @"Bitte einen neuen Dateinamen wählen.";
    LW::Movie local;
    auto &m=prepared?*prepared:local;
    if ((!prepared && !m.open(source)) || !m.seek(0)) return @"Kann das Video nicht lesen.";
    auto track=m.track;
    CMTimeRange range=track.timeRange;
    auto first=[m.out copyNextSampleBuffer];
    if (!first) return reason(m.reader.error,@"Kein lesbares Bild.");
    CMTime pts=CMSampleBufferGetPresentationTimeStamp(first);
    shared_ptr<Preview> p;
    int w=0,h=0;
    if (gpu) {
      auto buf=CMSampleBufferGetImageBuffer(first);
      bool swap=fabs(track.preferredTransform.b)>.5;
      if (buf && CVPixelBufferGetPlaneCount(buf)==2) {
        w=int(swap?CVPixelBufferGetHeight(buf):CVPixelBufferGetWidth(buf));
        h=int(swap?CVPixelBufferGetWidth(buf):CVPixelBufferGetHeight(buf));
      }
    } else {
      p=unpack(m,first);
      CFRelease(first);first=nullptr;
      if (p) w=p->w,h=p->h;
    }
    // Releases the first sample on every early return of the GPU path.
    struct Hold { CMSampleBufferRef s; ~Hold(){ if(s) CFRelease(s); } } held{first};
    if (!w || (w&1) || (h&1)) return @"Das Bildformat wird nicht unterstützt.";
    NSError *err=nil;
    bool mp4=[target.pathExtension.lowercaseString isEqual:@"mp4"];
    Scratch tmp{[target.URLByDeletingLastPathComponent URLByAppendingPathComponent:
        [NSString stringWithFormat:@".%@.%@",NSUUID.UUID.UUIDString,mp4?@"mp4":@"mov"]]};
    AVAssetWriter *writer=[[AVAssetWriter alloc] initWithURL:tmp.url fileType:(mp4?AVFileTypeMPEG4:AVFileTypeQuickTimeMovie) error:&err];
    if (!writer) return reason(err,@"Kein Schreibzugriff.");
    bool camera=hdrOutput==3;
    bool swapAxes=camera && fabs(track.preferredTransform.b)>.5;
    int codedW=swapAxes?h:w,codedH=swapAxes?w:h;
    bool share=mp4&&!hdrOutput;
    writer.shouldOptimizeForNetworkUse=mp4;
    writer.movieTimeScale=600000;
    NSMutableDictionary *compression=[@{AVVideoProfileLevelKey:@"HEVC_Main10_AutoLevel",
          AVVideoAverageBitRateKey:@(int(clamp(w*double(h)*m.fps*.24,6000000.,120000000.))),
          // The media engine is the export's bottleneck once frames come from the GPU.
          @"PrioritizeEncodingSpeedOverQuality":@YES} mutableCopy];
    if(camera){
      double rate=track.estimatedDataRate;
      if(rate>0)compression[AVVideoAverageBitRateKey]=@(int(clamp(rate,w*double(h)*m.fps*.18,200000000.)));
      [compression removeObjectForKey:@"PrioritizeEncodingSpeedOverQuality"];
    }
    if(share){
      compression[AVVideoProfileLevelKey]=AVVideoProfileLevelH264HighAutoLevel;
      [compression removeObjectForKey:@"PrioritizeEncodingSpeedOverQuality"];
    }
    if(hdrOutput){
      compression[AVVideoExpectedSourceFrameRateKey]=@(camera?round(m.fps):m.fps);
      compression[(id)kVTCompressionPropertyKey_HDRMetadataInsertionMode]=(id)(hdrOutput==2?kVTHDRMetadataInsertionMode_None:kVTHDRMetadataInsertionMode_Auto);
      compression[(id)kVTCompressionPropertyKey_PreserveDynamicHDRMetadata]=@NO;
    }
    auto settings=@{AVVideoCodecKey:share?AVVideoCodecTypeH264:AVVideoCodecTypeHEVC, AVVideoWidthKey:@(codedW), AVVideoHeightKey:@(codedH),
        AVVideoCompressionPropertiesKey:compression,
        AVVideoColorPropertiesKey:@{AVVideoColorPrimariesKey:hdrOutput?AVVideoColorPrimaries_ITU_R_2020:AVVideoColorPrimaries_ITU_R_709_2,
          AVVideoTransferFunctionKey:hdrOutput?AVVideoTransferFunction_ITU_R_2100_HLG:AVVideoTransferFunction_ITU_R_709_2,
          AVVideoYCbCrMatrixKey:hdrOutput?AVVideoYCbCrMatrix_ITU_R_2020:AVVideoYCbCrMatrix_ITU_R_709_2}};
    if (![writer canApplyOutputSettings:settings forMediaType:AVMediaTypeVideo])
      return share?@"H.264 ist für dieses Format nicht verfügbar.":@"HEVC Main 10 ist für dieses Format nicht verfügbar.";
    AVAssetWriterInput *video=[AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:settings];
    if(camera)video.transform=track.preferredTransform;
    video.mediaTimeScale=track.naturalTimeScale;
    auto adaptor=[AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:video
        sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange),
          (id)kCVPixelBufferWidthKey:@(codedW),(id)kCVPixelBufferHeightKey:@(codedH),
          (id)kCVPixelBufferIOSurfacePropertiesKey:@{},(id)kCVPixelBufferMetalCompatibilityKey:@YES}];
    if (![writer canAddInput:video]) return @"Videoencoder nicht verfügbar.";
    [writer addInput:video];
    AVAssetTrack *a=[m.asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
    AVAssetReader *ar=nil;
    AVAssetReaderTrackOutput *ao=nil;
    AVAssetWriterInput *audio=nil;
    if (a) {
      ar=[[AVAssetReader alloc] initWithAsset:m.asset error:&err];
      ao=[[AVAssetReaderTrackOutput alloc] initWithTrack:a outputSettings:nil];
      audio=[AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:nil
               sourceFormatHint:(__bridge CMFormatDescriptionRef)a.formatDescriptions.firstObject];
      if (![ar canAddOutput:ao] || ![writer canAddInput:audio]) return @"Tonspur kann nicht kopiert werden.";
      [ar addOutput:ao];
      [writer addInput:audio];
      ar.timeRange=range;
      if (![ar startReading]) return reason(ar.error,@"Tonspur nicht lesbar.");
    }
    if (![writer startWriting]) return reason(writer.error,@"Export konnte nicht starten.");
    [writer startSessionAtSourceTime:range.start];
    auto append=[&](CVPixelBufferRef b,CMTime time){
      if(hdrOutput){
        CVBufferSetAttachment(b,kCVImageBufferColorPrimariesKey,kCVImageBufferColorPrimaries_ITU_R_2020,kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(b,kCVImageBufferTransferFunctionKey,kCVImageBufferTransferFunction_ITU_R_2100_HLG,kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(b,kCVImageBufferYCbCrMatrixKey,kCVImageBufferYCbCrMatrix_ITU_R_2020,kCVAttachmentMode_ShouldPropagate);
      }
      return [adaptor appendPixelBuffer:b withPresentationTime:time];
    };
    double done=0;
    bool sound=audio!=nil,firstAudio=true;
    NSString *failure=nil;
    double active=NSProcessInfo.processInfo.systemUptime;
    struct Flight { CMSampleBufferRef in; CVPixelBufferRef out; CMTime pts; id<MTLCommandBuffer> work; };
    std::deque<Flight> flights;
    bool pending=gpu!=nullptr;  // GPU path: frames left to read, render or append
    auto land=[&](Flight &f){
      CFRelease(f.in);if(f.out)CVPixelBufferRelease(f.out);
    };
    while ((p || pending || sound) && !failure) {
      @autoreleasepool {
        if (!progress(done)) {failure=@"Export abgebrochen.";break;}
        if (writer.status!=AVAssetWriterStatusWriting) {failure=reason(writer.error,@"Schreibfehler.");break;}
        bool work=false;
        if (sound && audio.readyForMoreMediaData) {
          CMSampleBufferRef sample=[ao copyNextSampleBuffer];
          if (sample) {
            if (firstAudio) {
              // AVFoundation synthesizes a 2112-sample priming trim on OPPO
              // AAC that starts at track time zero. AVCapture-style packets
              // with negative preroll already carry their own timing.
              firstAudio=false;
              auto trim=(CFDictionaryRef)CMGetAttachment(sample,kCMSampleBufferAttachmentKey_TrimDurationAtStart,nullptr);
              auto desc=CMSampleBufferGetFormatDescription(sample);
              auto format=desc?CMAudioFormatDescriptionGetStreamBasicDescription(desc):nullptr;
              if(trim && format && format->mFormatID==kAudioFormatMPEG4AAC &&
                 CMTimeCompare(CMSampleBufferGetPresentationTimeStamp(sample),kCMTimeZero)==0 &&
                 CMTimeCompare(a.timeRange.start,kCMTimeZero)==0 &&
                 CMTimeCompare(CMTimeMakeFromDictionary(trim),CMTimeMake(2112,format->mSampleRate))==0){
                auto zero=CMTimeCopyAsDictionary(kCMTimeZero,kCFAllocatorDefault);
                CMSetAttachment(sample,kCMSampleBufferAttachmentKey_TrimDurationAtStart,zero,kCMAttachmentMode_ShouldPropagate);
                CFRelease(zero);
              }
            }
            if (![audio appendSampleBuffer:sample]) failure=reason(writer.error,@"Fehler in der Tonspur.");
            CFRelease(sample);
          } else {
            if (ar.status!=AVAssetReaderStatusCompleted) failure=reason(ar.error,@"Tonspur unvollständig.");
            [audio markAsFinished];
            sound=false;
          }
          work=true;
        }
        if (pending) {
          // Keep a few frames in flight so decoding, GPU and encoder overlap.
          while (held.s || (flights.size()<3 && m.reader.status==AVAssetReaderStatusReading)) {
            CMSampleBufferRef s=held.s?:[m.out copyNextSampleBuffer];
            held.s=nullptr;
            if (!s) break;
            CMTime t=CMSampleBufferGetPresentationTimeStamp(s);
            CVPixelBufferRef b=nullptr;
            auto in=CMSampleBufferGetImageBuffer(s);
            id<MTLCommandBuffer> cb=nil;
            if (in && adaptor.pixelBufferPool &&
                CVPixelBufferPoolCreatePixelBuffer(nullptr,adaptor.pixelBufferPool,&b)==kCVReturnSuccess)
              cb=gpu(in,b,int(round((CMTimeGetSeconds(t)-m.start)*m.fps)));
            flights.push_back({s,b,t,cb});
            if (!cb) {failure=@"Bild konnte nicht berechnet werden.";break;}
            work=true;
          }
          if (failure) break;
          if (!flights.empty() && video.readyForMoreMediaData) {
            auto f=flights.front();flights.pop_front();
            [f.work waitUntilCompleted];
            bool ok=f.work.status==MTLCommandBufferStatusCompleted &&
                    append(f.out,f.pts);
            done=clamp((CMTimeGetSeconds(f.pts)-m.start)/m.duration,0.,.995);
            land(f);
            if (!ok) {failure=reason(writer.error,@"Bild konnte nicht encodiert werden.");break;}
            work=true;
          }
          if (flights.empty() && m.reader.status!=AVAssetReaderStatusReading) {
            if (m.reader.status!=AVAssetReaderStatusCompleted)
              failure=reason(m.reader.error,@"Videospur unvollständig.");
            [video markAsFinished];
            pending=false;
          }
        }
        if (p && video.readyForMoreMediaData) {
          Frame f=render(*p);
          if(camera){
            auto t=track.preferredTransform;
            Frame raw(f.size());
            parallel(codedH,[&](int y){
              for(int x=0;x<codedW;x++){
                int a=swapAxes?y:x,b=swapAxes?x:y;
                if((swapAxes?t.c:t.a)<0)a=w-1-a;
                if((swapAxes?t.b:t.d)<0)b=h-1-b;
                raw[y*codedW+x]=f[b*w+a];
              }
            });
            f.swap(raw);
          }
          CVPixelBufferRef b=nullptr;
          bool ok=adaptor.pixelBufferPool &&
              CVPixelBufferPoolCreatePixelBuffer(nullptr,adaptor.pixelBufferPool,&b)==kCVReturnSuccess &&
              pack(f,b,codedW,codedH,hdrOutput,camera&&!m.hdrTransfer) && append(b,pts);
          if (b) CVPixelBufferRelease(b);
          if (!ok) {failure=reason(writer.error,@"Bild konnte nicht encodiert werden.");break;}
          done=clamp((CMTimeGetSeconds(pts)-m.start)/m.duration,0.,.995);
          p.reset();
          auto s=[m.out copyNextSampleBuffer];
          if (s) {
            pts=CMSampleBufferGetPresentationTimeStamp(s);
            p=unpack(m,s);
            CFRelease(s);
            if (!p || p->w!=w || p->h!=h) failure=@"Ungültiges Bild im Video.";
          } else {
            if (m.reader.status!=AVAssetReaderStatusCompleted)
              failure=reason(m.reader.error,@"Videospur unvollständig.");
            [video markAsFinished];
          }
          work=true;
        }
        if (work) active=NSProcessInfo.processInfo.systemUptime;
        else if (NSProcessInfo.processInfo.systemUptime-active>60) failure=@"Encoder antwortet nicht.";
        else std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
    for (auto &f:flights) { [f.work waitUntilCompleted]; land(f); }
    if (failure) { [writer cancelWriting]; [m.reader cancelReading]; [ar cancelReading]; return failure; }
    [writer endSessionAtSourceTime:CMTimeRangeGetEnd(range)];
    auto sem=dispatch_semaphore_create(0);
    [writer finishWritingWithCompletionHandler:^{dispatch_semaphore_signal(sem);}];
    dispatch_semaphore_wait(sem,DISPATCH_TIME_FOREVER);
    if (writer.status!=AVAssetWriterStatusCompleted) return reason(writer.error,@"Export unvollständig.");
    if (!progress(.999)) return @"Export abgebrochen.";
    if(camera && !cameraBrand(tmp.url))return @"MP4-Kennzeichnung konnte nicht geschrieben werden.";
    if (![fm moveItemAtURL:tmp.url toURL:target error:&err]) return reason(err,@"Speichern fehlgeschlagen.");
    progress(1);
    return nil;
  }
}
} // namespace atelier
