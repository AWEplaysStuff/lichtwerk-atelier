#pragma once
#include "Library.h"
#include "Develop.h"
#include "Photo.h"
namespace atelier {
struct Job {
  NSURL *source;
  Edit edit;
  bool automatic;
  double cost;
  int hdrOutput=0; // 0 SDR, 1 Dolby Vision with HLG base, 2 brighter HLG, 3 camera layout
  bool share=false;
};
inline S outputName(const Job &j){
  return [NSString stringWithFormat:@"%@ – %@%@",j.source.lastPathComponent.stringByDeletingPathExtension,
           catalog[j.edit.look][@"name"],j.hdrOutput==3?@" Kamera HDR":j.share?@" Chat":j.hdrOutput==2?@" HLG":j.hdrOutput?@" HDR":@""];
}
inline NSURL *freshPath(NSURL *folder,S stem,S ext=@"mov") {
  for(int n=1;;n++){
    S name=n==1?[stem stringByAppendingPathExtension:ext]:[NSString stringWithFormat:@"%@ (%d).%@",stem,n,ext];
    auto file=[folder URLByAppendingPathComponent:name];
    if(![NSFileManager.defaultManager fileExistsAtPath:file.path])return file;
  }
}
struct Results {
  int saved=0;
  NSMutableArray<NSString *> *errors=[NSMutableArray array];
};
using Update=std::function<void(int,S,double,double)>;
inline Results runJobs(vector<Job> jobs,NSURL *target,bool folder,atomic_bool &cancel,Update update){
  Results results;
  double total=0,done=0;
  for(auto &j:jobs){
    if(cancel.load())return results;
    LW::Movie m;
    j.cost=1;
    if(isPhoto(j.source)){j.edit.mode=2;j.cost=60e6;continue;}  // about one second of 4K video
    if(m.open(j.source)){
      if(j.automatic||m.hdrTransfer)j.edit.mode=detect(m);
      auto size=m.track.naturalSize;
      j.cost=max(1.,m.duration*m.fps*size.width*size.height);
    }
  }
  for(auto &j:jobs)total+=j.cost;
  double start=CACurrentMediaTime();
  for(int i=0;i<jobs.size()&&!cancel.load();i++)@autoreleasepool{
    auto &j=jobs[i];
    bool still=isPhoto(j.source);
    auto file=folder?freshPath(target,outputName(j),still?@"jpg":(j.hdrOutput||j.share)?@"mp4":@"mov"):target;
    double last=-1;
    if(still){
      update(i,file.lastPathComponent,done/total,-1);
      NSString *error=nil;
      auto photo=Photo::open(j.source);
      auto p=photo?photo->develop(j.edit):nullptr;
      if(cancel.load())break;
      if(!p)error=@"Foto nicht lesbar";
      else if(!cancel.load()){
        auto gpu=Develop::forStills();  // freed after this photo: full size needs several GB
        Frame f=gpu?gpu->still(*p,j.edit):j.edit.render(*p);
        if(cancel.load())break;
        error=writePhoto(f,p->w,p->h,photo->meta,file,j.hdrOutput);
      }
      if(!error)results.saved++;
      else if(!cancel.load())[results.errors addObject:[NSString stringWithFormat:@"%@ – %@",j.source.lastPathComponent,error]];
      done+=j.cost;
      update(i,file.lastPathComponent,done/total,-1);
      continue;
    }
    LW::Movie m;
    bool opened=m.open(j.source);
    auto gpu=opened?Develop::make(j.edit,m,j.hdrOutput):nullptr;
    auto error=writeMovie(j.source,file,[&](const Preview &p){return j.edit.render(p);},[&](double u){
      if(cancel.load())return false;
      double elapsed=CACurrentMediaTime()-start;
      if(elapsed-last>.12||u>=1){
        last=elapsed;
        double fraction=(done+j.cost*u)/total;
        update(i,file.lastPathComponent,fraction,elapsed>2 && fraction>.0001?elapsed*(1-fraction)/fraction:-1);
      }
      return true;
    },gpu,opened?&m:nullptr,j.hdrOutput);
    if(!error)results.saved++;
    else if(!cancel.load())[results.errors addObject:[NSString stringWithFormat:@"%@ – %@",j.source.lastPathComponent,error]];
    done+=j.cost;
  }
  return results;
}
}
