#include "Export.h"
#include <cassert>
int main(int argc,char **argv){
 @autoreleasepool {
   Grade g;g.index=11;
   int count=0;
   NSString *message=atelier::writeMovie([NSURL fileURLWithPath:@(argv[1])],[NSURL fileURLWithPath:@(argv[2])],
     [&](const Preview &p){count++; return process(p.pixels,p.w,p.h,g,p.time);},
     [&](double f){return argc<4 || count<3;});
   NSLog(@"%d Bilder · %@",count,message?:@"OK");
   return message ? 1:0;
 }
}
