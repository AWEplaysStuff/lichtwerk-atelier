#pragma once
#include "preview.h"
#include "hdr.h"
#import <AVFoundation/AVFoundation.h>
namespace LW {
// Never pass a log frame through an automatic HDR / display conversion.
struct Movie {
  AVAsset *asset = nil;
  AVAssetTrack *track = nil;
  AVAssetReader *reader = nil;
  AVAssetReaderTrackOutput *out = nil;
  double start = 0, duration = 0, fps = 30, last = -1;
  bool full = false;
  int hdrTransfer = 0;
  bool open(NSURL *url) {
    asset = [AVURLAsset URLAssetWithURL:url options:nil];
    track = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
    if (!track)
      return false;
    start = CMTimeGetSeconds(track.timeRange.start);
    duration = CMTimeGetSeconds(track.timeRange.duration);
    if (track.nominalFrameRate > 0)
      fps = track.nominalFrameRate;
    auto fmt =
        (__bridge CMFormatDescriptionRef)track.formatDescriptions.firstObject;
    auto transfer=fmt?CMFormatDescriptionGetExtension(fmt,kCMFormatDescriptionExtension_TransferFunction):nullptr;
    hdrTransfer=transfer && CFEqual(transfer,kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG)?1:
                transfer && CFEqual(transfer,kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ)?2:0;
    full = fmt && CMFormatDescriptionGetExtension(
                      fmt, kCMFormatDescriptionExtension_FullRangeVideo) ==
                      kCFBooleanTrue;
    return isfinite(start) && isfinite(duration) && duration > 0;
  }
  bool seek(double sec) {
    [reader cancelReading];
    reader = [[AVAssetReader alloc] initWithAsset:asset error:nil];
    OSType type = full ? kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
                       : kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange;
    out = [[AVAssetReaderTrackOutput alloc]
         initWithTrack:track
        outputSettings:@{
          (id)kCVPixelBufferPixelFormatTypeKey : @(type),
          (id)kCVPixelBufferMetalCompatibilityKey : @YES
        }];
    out.alwaysCopiesSampleData = NO;
    if (![reader canAddOutput:out])
      return false;
    [reader addOutput:out];
    reader.timeRange = CMTimeRangeMake(
        CMTimeMakeWithSeconds(start + sec, 600000), kCMTimePositiveInfinity);
    return [reader startReading];
  }
  shared_ptr<Preview> read(double sec) {
    sec = clamp(sec, 0., max(0., duration - 1.1 / fps));
    if (last < 0 || sec <= last + .2 / fps || sec - last > .35) {
      if (!seek(max(0., sec - .6 / fps)))
        return {};
    }
    CMSampleBufferRef s = nullptr;
    do {
      if (s)
        CFRelease(s);
      s = [out copyNextSampleBuffer];
      if (!s) {
        last = -1;
        return {};
      }
      last =
          CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(s)) - start;
    } while (last + .5 / fps < sec);
    auto buf = CMSampleBufferGetImageBuffer(s);
    auto p = make_shared<Preview>();
    if (!buf || CVPixelBufferGetPlaneCount(buf) != 2 ||
        CVPixelBufferLockBaseAddress(buf, kCVPixelBufferLock_ReadOnly)) {
      CFRelease(s);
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
        p->pixels[row * p->w + x] = hdrTransfer?hdr::decode(C{R,G,B},hdrTransfer):C{R,G,B};
      }
    });
    CVPixelBufferUnlockBaseAddress(buf, kCVPixelBufferLock_ReadOnly);
    CFRelease(s);
    return p;
  }
};
} // namespace LW
