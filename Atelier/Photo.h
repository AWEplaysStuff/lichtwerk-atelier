#pragma once
// Photos: RAW (DNG and other camera formats) through Core Image's RAW engine, other images as they are.
// The result is a Preview in sRGB code values, which the look pipeline treats like Rec.709 video
// (mode 2) and the viewer shows as sRGB, so preview and export match.
#import <CoreImage/CoreImage.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <mutex>
#include "Color.h"
namespace atelier {
constexpr int PhotoSide=4096;  // working size of the preview; exports use the full size
inline bool isPhoto(NSURL *u) {
  UTType *t=[UTType typeWithFilenameExtension:u.pathExtension];
  return t && [t conformsToType:UTTypeImage];
}
struct Photo {
  CIRAWFilter *raw=nil;   // nil for JPEG, HEIC, TIFF …
  CIImage *plain=nil;
  float kelvin=0,tint=0;  // as shot
  int w=0,h=0;            // oriented, full size
  NSDictionary *meta=nil; // source properties, copied into exports
  S camera=@"",info=@"";
  std::mutex lock;        // CIRAWFilter is not thread safe
  vector<float> key;shared_ptr<Preview> cached;

  static shared_ptr<Photo> open(NSURL *u) {
    auto p=make_shared<Photo>();
    CGImageSourceRef src=CGImageSourceCreateWithURL((__bridge CFURLRef)u,nil);
    if(src){
      p->meta=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src,0,nil));
      CFRelease(src);
    }
    UTType *type=[UTType typeWithFilenameExtension:u.pathExtension];
    if([type conformsToType:UTTypeRAWImage])p->raw=[CIRAWFilter filterWithImageURL:u];  // it would also take a JPEG
    if(p->raw && !p->raw.outputImage)p->raw=nil;
    if(p->raw){
      p->kelvin=p->raw.neutralTemperature;p->tint=p->raw.neutralTint;
      CGRect e=p->raw.outputImage.extent;p->w=e.size.width;p->h=e.size.height;
    }else{
      p->plain=[CIImage imageWithContentsOfURL:u options:@{kCIImageApplyOrientationProperty:@YES}];
      if(!p->plain)return nullptr;
      CGRect e=p->plain.extent;p->w=e.size.width;p->h=e.size.height;
    }
    if(p->w<2||p->h<2)return nullptr;
    NSDictionary *tiff=p->meta[@"{TIFF}"],*exif=p->meta[@"{Exif}"];
    p->camera=[tiff[@"Model"] isKindOfClass:NSString.class]?tiff[@"Model"]:@"";
    NSMutableArray *parts=[NSMutableArray array];
    if(p->raw)[parts addObject:u.pathExtension.uppercaseString];
    id iso=[exif[@"ISOSpeedRatings"] isKindOfClass:NSArray.class]?[exif[@"ISOSpeedRatings"] firstObject]:nil;
    if(iso)[parts addObject:[NSString stringWithFormat:@"ISO %@",iso]];
    if(NSNumber *t=exif[@"ExposureTime"])
      [parts addObject:t.doubleValue<1?[NSString stringWithFormat:@"1/%.0f s",1/t.doubleValue]:[NSString stringWithFormat:@"%.1f s",t.doubleValue]];
    if(NSNumber *f=exif[@"FNumber"])[parts addObject:[NSString stringWithFormat:@"f/%.1f",f.doubleValue]];
    p->info=[parts componentsJoinedByString:@"   ·   "];
    return p;
  }
  static float temperature(float shot,float v){return shot*exp2f(v*.01f);}
  // The picture with the RAW settings of e, long side at most `side` pixels (0 = full size).
  shared_ptr<Preview> develop(const Edit &e,int side=0) {
    std::lock_guard<std::mutex> g(lock);
    vector<float> k(e.v+RawTemp,e.v+Dials);k.push_back(side);
    if(cached && k==key)return cached;
    float scale=side>0?min(1.f,float(side)/max(w,h)):1.f;
    CIImage *im;
    if(raw){
      raw.scaleFactor=scale;
      raw.neutralTemperature=temperature(kelvin,e.v[RawTemp]);
      raw.neutralTint=tint+e.v[RawTint]*1.5f;
      raw.exposure=e.v[RawExposure];
      raw.extendedDynamicRangeAmount=e.v[RawTone]>0?1:0;  // keep the light above white for the shoulder below
      if(raw.luminanceNoiseReductionSupported)raw.luminanceNoiseReductionAmount=e.v[RawNoise]*.01f;
      if(raw.colorNoiseReductionSupported)raw.colorNoiseReductionAmount=e.v[RawChroma]*.01f;
      if(raw.sharpnessSupported)raw.sharpnessAmount=e.v[RawSharp]*.01f;
      im=raw.outputImage;
    }else{
      im=plain;
      if(scale<1)im=[im imageByApplyingFilter:@"CILanczosScaleTransform" withInputParameters:@{kCIInputScaleKey:@(scale)}];
      if(e.v[RawExposure])im=[im imageByApplyingFilter:@"CIExposureAdjust" withInputParameters:@{kCIInputEVKey:@(e.v[RawExposure])}];
      if(e.v[RawTemp]||e.v[RawTint])
        im=[im imageByApplyingFilter:@"CITemperatureAndTint" withInputParameters:@{
          @"inputNeutral":[CIVector vectorWithX:6500 Y:0],
          @"inputTargetNeutral":[CIVector vectorWithX:6500*exp2f(-e.v[RawTemp]*.01f) Y:-e.v[RawTint]*1.5f]}];
    }
    if(!im)return nullptr;
    CGRect r=CGRectIntegral(im.extent);
    auto p=make_shared<Preview>();
    p->w=r.size.width;p->h=r.size.height;
    p->pixels.resize(size_t(p->w)*p->h);
    static_assert(sizeof(C)==4*sizeof(float));
    static CIContext *context=[CIContext contextWithOptions:@{kCIContextWorkingFormat:@(kCIFormatRGBAh),kCIContextCacheIntermediates:@NO}];
    static CGColorSpaceRef srgb=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    [context render:im toBitmap:p->pixels.data() rowBytes:sizeof(C)*p->w bounds:r format:kCIFormatRGBAf colorSpace:srgb];
    // Lichter retten: roll everything above the knee into the range up to white, hue kept.
    float knee=1-.45f*e.v[RawTone]*.01f;
    parallel(p->h,[&](int j){
      for(C *c=&p->pixels[size_t(j)*p->w],*end=c+p->w;c<end;c++){
        float m=hi(*c);
        if(knee<1 && m>knee){float t=knee+(1-knee)*(1-expf(-(m-knee)/(1-knee)));*c=*c*(t/m);}
        *c=limit(*c);
      }
    });
    key=k;cached=p;
    return p;
  }
};
// Writes the developed frame as JPEG, HEIC (10 bit) or 16-bit TIFF, chosen by the file extension.
inline NSString *writePhoto(const Frame &f,int w,int h,NSDictionary *meta,NSURL *file,bool hdrOutput=false) {
  S ext=file.pathExtension.lowercaseString;
  bool tiff=[ext hasPrefix:@"tif"],heic=[ext isEqual:@"heic"]||[ext isEqual:@"heif"];
  NSMutableData *data=[NSMutableData dataWithLength:size_t(w)*h*8];
  auto px=(uint16_t *)data.mutableBytes;
  parallel(h,[&](int j){
    for(int i=j*w;i<(j+1)*w;i++){
      C c=limit(f[i])*65535.f+.5f;
      px[4*i]=c.r;px[4*i+1]=c.g;px[4*i+2]=c.b;px[4*i+3]=65535;
    }
  });
  auto provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  auto cs=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  auto image=CGImageCreate(w,h,16,64,8*w,cs,kCGBitmapByteOrder16Host|kCGImageAlphaNoneSkipLast,provider,nullptr,false,kCGRenderingIntentDefault);
  CGDataProviderRelease(provider);CGColorSpaceRelease(cs);
  UTType *type=tiff?UTTypeTIFF:heic?UTTypeHEIC:UTTypeJPEG;
  NSMutableDictionary *props=[NSMutableDictionary dictionary];
  for(S k in @[@"{Exif}",@"{GPS}",@"{TIFF}"])if(meta[k])props[k]=[meta[k] mutableCopy];
  props[(id)kCGImagePropertyOrientation]=@1;  // the pixels are already upright
  NSMutableDictionary *t=props[@"{TIFF}"];[t removeObjectForKey:@"Orientation"];
  if(!tiff)props[(id)kCGImageDestinationLossyCompressionQuality]=@.95;
  if(heic)props[(id)kCGImagePropertyDepth]=@10;
  if(hdrOutput){
    if(@available(macOS 15.0,*)){
      CIImage *base=[[CIImage imageWithCGImage:image] imageBySettingProperties:props];
      CGImageRelease(image);
      if(![ext isEqual:@"jpg"] && ![ext isEqual:@"jpeg"])return @"HDR-Fotos benötigen die Endung .jpg.";
      NSMutableData *linear=[NSMutableData dataWithLength:size_t(w)*h*8];
      auto dst=(_Float16 *)linear.mutableBytes;
      auto decode=[](float x){return x<=.04045f?x/12.92f:powf((x+.055f)/1.055f,2.4f);};
      parallel(h,[&](int j){
        for(int i=j*w;i<(j+1)*w;i++){
          C c=limit(f[i]);
          C rgb={decode(c.r),decode(c.g),decode(c.b)};
          float x=hi(rgb);
          rgb*=1.f+3.f*x*x;
          dst[4*i]=rgb.r;dst[4*i+1]=rgb.g;dst[4*i+2]=rgb.b;dst[4*i+3]=1;
        }
      });
      auto space=CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
      CIImage *bright=[CIImage imageWithBitmapData:linear bytesPerRow:w*8 size:CGSizeMake(w,h) format:kCIFormatRGBAh colorSpace:space];
      CGColorSpaceRelease(space);
      if(@available(macOS 26.0,*))bright=[bright imageBySettingContentHeadroom:4.f];
      auto ctx=[CIContext contextWithOptions:@{kCIContextCacheIntermediates:@NO}];
      auto srgb=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
      NSData *jpeg=[ctx JPEGRepresentationOfImage:base colorSpace:srgb options:@{
        kCIImageRepresentationHDRImage:bright,(id)kCGImageDestinationLossyCompressionQuality:@.95}];
      CGColorSpaceRelease(srgb);
      auto src=jpeg?CGImageSourceCreateWithData((__bridge CFDataRef)jpeg,nil):nullptr;
      auto map=src?CGImageSourceCopyAuxiliaryDataInfoAtIndex(src,0,kCGImageAuxiliaryDataTypeISOGainMap):nullptr;
      if(src)CFRelease(src);
      if(!map)return @"Die HDR-Helligkeitskarte konnte nicht erstellt werden.";
      CFRelease(map);
      return [jpeg writeToURL:file options:NSDataWritingWithoutOverwriting error:nil]?nil:@"HDR-Foto konnte nicht gespeichert werden.";
    }
    CGImageRelease(image);
    return @"HDR-Fotos benötigen macOS 15 oder neuer.";
  }
  auto dest=CGImageDestinationCreateWithURL((__bridge CFURLRef)file,(__bridge CFStringRef)type.identifier,1,nil);
  if(!dest){CGImageRelease(image);return @"Datei lässt sich nicht anlegen.";}
  CGImageDestinationAddImage(dest,image,(__bridge CFDictionaryRef)props);
  bool ok=CGImageDestinationFinalize(dest);
  CFRelease(dest);CGImageRelease(image);
  return ok?nil:@"Bild konnte nicht geschrieben werden.";
}
}
