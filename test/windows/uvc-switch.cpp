#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <cstdio>
#include <algorithm>
#include <chrono>
using Clock=std::chrono::steady_clock;
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#define OK(x) do { HRESULT hr=(x); if(FAILED(hr)){printf("Failed %s hr=%08lx\n",#x,hr);return 1;} }while(0)
// Windows Media Foundation. Inspect MJPEG frames in memory without saving video.
// Usage: uvc-switch.exe [switches] [frames_per_segment]
int main(int argc,char**argv){
 const int changes=argc>1?atoi(argv[1]):120, frames=argc>2?atoi(argv[2]):31;
 if(argc>3 || changes<1 || changes>10000 || frames<2 || frames>10000){
    fprintf(stderr,"usage: uvc-switch.exe [1..10000 switches] [2..10000 frames]\n");
    return 2;
 }
 setvbuf(stdout,nullptr,_IONBF,0);
 OK(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
 OK(MFStartup(MF_VERSION));
 IMFAttributes *a=nullptr; IMFActivate **dev=nullptr; UINT32 count=0;
 OK(MFCreateAttributes(&a,1));
 OK(a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
 OK(MFEnumDeviceSources(a,&dev,&count));
 IMFMediaSource *src=nullptr;
 for(UINT32 i=0;i<count;i++){
    wchar_t n[256]={};
    if(SUCCEEDED(dev[i]->GetString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,n,256,nullptr)) && !wcscmp(n,L"Avaota F2 OV13850")){
       OK(dev[i]->ActivateObject(IID_PPV_ARGS(&src)));
       printf("Opened %ls once\n",n); break;
    }
 }
 if(!src){fprintf(stderr,"Avaota F2 OV13850 not found\n");return 2;}
 IMFSourceReader *r=nullptr;
 OK(MFCreateSourceReaderFromMediaSource(src,nullptr,&r));
 const DWORD s=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
 IMFMediaType *m[3]={};
 for(DWORD i=0;;i++){
    IMFMediaType *t=nullptr;
    if(FAILED(r->GetNativeMediaType(s,i,&t)))break;
    GUID code={}; UINT64 sz=0,rate=0;
    t->GetGUID(MF_MT_SUBTYPE,&code);t->GetUINT64(MF_MT_FRAME_SIZE,&sz); t->GetUINT64(MF_MT_FRAME_RATE,&rate);
    int w=sz>>32,h=(int)sz;
    if(code==MFVideoFormat_MJPG && (UINT32)rate && (rate>>32)==30ULL*(UINT32)rate && ((w==1280&&h==720)||(w==2560&&h==1440)||(w==1920&&h==1080))){
       printf("Native MJPG %dx%d %u/%u\n",w,h,(unsigned)(rate>>32),(unsigned)rate);
       m[w==2560?2:(w==1920)]=t;
    }else t->Release();
 }
 if(!m[0]||!m[1]||!m[2]){fprintf(stderr,"Missing MJPEG mode\n");return 3;}
 int seq[]={0,1,2,0,2,1};
 int totalErrors=0;
 for(int run=0;run<=changes;++run){
    int k=seq[run%6];
    printf("run=%02d ",run);
    auto change=Clock::now(),previous=change;
    double openMS=0,maxGap=0;
    OK(r->Flush(s));
    OK(r->SetCurrentMediaType(s,nullptr,m[k]));
    int n=0,err=0;LONGLONG start=0,last=0;
    while(n<frames){
       IMFSample *p=nullptr;DWORD flags=0;LONGLONG ts=0;
       OK(r->ReadSample(s,0,nullptr,&flags,&ts,&p));
       if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM))return 4;
       if(!p)continue;
       auto now=Clock::now();
       double dt=std::chrono::duration<double,std::milli>(now-previous).count();
       if(n==0) openMS=dt;
       else if(dt>maxGap)maxGap=dt;
       previous=now;
       IMFMediaBuffer *b=nullptr; OK(p->ConvertToContiguousBuffer(&b));
       BYTE *d=nullptr;DWORD len; OK(b->Lock(&d,nullptr,&len));
       bool good=len>10&&d[0]==255&&d[1]==216&&d[len-2]==255&&d[len-1]==217;
       unsigned w=0,h=0;
       for(unsigned j=2;j+9<len&&d[j]==255;){
          if(d[j+1]==0xc0){h=d[j+5]*256+d[j+6];w=d[j+7]*256+d[j+8];break;}
          j+=2+d[j+2]*256+d[j+3];
       }
       if(!good||w!=(k==2?2560:k?1920:1280)||h!=(k==2?1440:k?1080:720)) {if(err++==0)printf("unexpected %ux%u marker=%d at %d\n",w,h,good,n);}
       b->Unlock();b->Release();p->Release();if(!n)start=ts;last=ts;n++;
    }
    if(last<=start){fprintf(stderr,"Invalid timestamps\n");return 6;}
    totalErrors+=err;
    printf("first_ms=%.2f worst_gap_ms=%.2f ",openMS,maxGap);
    printf("Requested %s frames=%d size_or_marker_errors=%d fps=%.3f\n",k==2?"1440p":k?"1080p":"720p",n,err,(n-1)*1e7/(last-start));
 }
 printf("switches=%d total_frames=%d errors=%d\n",changes,(changes+1)*frames,totalErrors);
 r->Release();src->Shutdown();src->Release();for(auto t:m)t->Release();
 for(UINT32 i=0;i<count;i++)dev[i]->Release();CoTaskMemFree(dev);a->Release();MFShutdown();CoUninitialize();return totalErrors?5:0;
}
