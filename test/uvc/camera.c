/* Avaota F2 / OV13850 UVC gadget. 720p30, 1080p30 and 1440p30 MJPEG, no audio. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <linux/videodev2.h>
#include <linux/usb/video.h>
#include <linux/usb/g_uvc.h>
#include <utils/plat_log.h>
#include <media/mpi_sys.h>
#include <media/mpi_vi.h>
#include <media/mpi_isp.h>
#include <mpi_venc.h>
#include <mpi_videoformat_conversion.h>

enum { FPS=30, CAP=512*1024, N=3 };
/* Keep this order identical to S51uvc. UVC frame indices start at 1. */
static const struct { unsigned w, h; } modes[]={
    {1280,720}, {1920,1080}, {2560,1440}
};
enum { MODE_COUNT=sizeof(modes)/sizeof(modes[0]) };
static unsigned probe=1, commit=1, pending;
static unsigned width, height;
static int fd, active, encfd=-1;
static unsigned sent, dropped, sessions, total_dropped;
static volatile sig_atomic_t done;
static void quit(int sig) { done=1; }
static struct { uint8_t *p; unsigned len; int busy; } buf[N];
static MPP_CHN_S vi={MOD_ID_VIU,0,0}, ve={MOD_ID_VENC,0,0};

#define CHECK(call) do { int rc=(call); if(rc) { \
    fprintf(stderr,"uvc: %s returned %#x errno=%d\n",#call,rc,errno); return -1; } } while(0)

static int camera_start(void)
{
    /* The SDK is verbose. Keep at most the last few sessions in tmpfs. */
    if(lseek(STDERR_FILENO,0,SEEK_CUR)>256*1024 && !ftruncate(STDERR_FILENO,0))
        lseek(STDERR_FILENO,0,SEEK_SET);
    MPP_SYS_CONF_S sys={.nAlignWidth=32};
    CHECK(AW_MPI_SYS_SetConf(&sys));
    CHECK(AW_MPI_SYS_Init());
    VI_ATTR_S v={0};
    v.type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    v.memtype=V4L2_MEMORY_MMAP;
    v.format.pixelformat=V4L2_PIX_FMT_NV21;
    v.format.field=V4L2_FIELD_NONE;
    v.format.colorspace=V4L2_COLORSPACE_REC709_PART_RANGE;
    v.format.width=width; v.format.height=height;
    v.nbufs=4; v.nplanes=2; v.fps=FPS;
    v.capturemode=V4L2_MODE_VIDEO;
    CHECK(AW_MPI_VI_CreateVipp(0));
    CHECK(AW_MPI_VI_SetVippAttr(0,&v));
    CHECK(AW_MPI_ISP_Run(0));
    CHECK(AW_MPI_VI_EnableVipp(0));
    CHECK(AW_MPI_VI_CreateVirChn(0,0,NULL));
    VENC_CHN_ATTR_S e={0};
    e.VeAttr.Type=PT_MJPEG;
    e.VeAttr.SrcPicWidth=width; e.VeAttr.SrcPicHeight=height;
    e.VeAttr.Field=VIDEO_FIELD_FRAME;
    e.VeAttr.PixelFormat=MM_PIXEL_FORMAT_YVU_SEMIPLANAR_420;
    e.VeAttr.stColorSpaceInfo.eColorSpace=map_v4l2_colorspace_to_COLOR_SPACE_E(v.format.colorspace);
    e.VeAttr.AttrMjpeg=(VENC_ATTR_MJPEG_S){.mbByFrame=TRUE,.mPicWidth=width,.mPicHeight=height,
        .mBufSize=2*1024*1024,.mThreshSize=CAP};
    if(width==2560) {
        /* 510 bytes per 125 us: leave headroom for MJPEG frame-size variation. */
        e.RcAttr.mRcMode=VENC_RC_MODE_MJPEGCBR;
        e.RcAttr.mAttrMjpegeCbr.mSrcFrmRate=FPS;
        e.RcAttr.mAttrMjpegeCbr.mDstFrmRate=FPS;
        e.RcAttr.mAttrMjpegeCbr.mBitRate=23000000;
    } else {
        e.RcAttr.mRcMode=VENC_RC_MODE_MJPEGFIXQP;
        e.RcAttr.mAttrMjpegeFixQp=(VENC_ATTR_MJPEG_FIXQP_S){.mSrcFrmRate=FPS,.mDstFrmRate=FPS,.mQfactor=65};
    }
    CHECK(AW_MPI_VENC_CreateChn(0,&e));
    if(width==2560) {
        /* Avoid the SDK's Q95 burst before the MJPEG rate controller settles. */
        VENC_PARAM_JPEG_S jpeg={.Qfactor=38};
        CHECK(AW_MPI_VENC_SetJpegParam(0,&jpeg));
    }
    VENC_FRAME_RATE_S rate={.SrcFrmRate=FPS,.DstFrmRate=FPS};
    CHECK(AW_MPI_VENC_SetFrameRate(0,&rate));
    CHECK(AW_MPI_SYS_Bind(&vi,&ve));
    CHECK(AW_MPI_VI_EnableVirChn(0,0));
    CHECK(AW_MPI_VENC_StartRecvPic(0));
    encfd=AW_MPI_VENC_GetHandle(0); /* Owned by the encoder channel. */
    if(encfd<0) return -1;
    return 0;
}

static void stop(void)
{
    if(!active) return;
    active=0;
    enum v4l2_buf_type type=V4L2_BUF_TYPE_VIDEO_OUTPUT;
    encfd=-1;
    if(ioctl(fd,VIDIOC_STREAMOFF,&type)<0) {
        perror("VIDIOC_STREAMOFF");
        done=1;
    }
    for(unsigned i=0;i<N;i++) buf[i].busy=0;
    AW_MPI_VI_DisableVirChn(0,0);
    AW_MPI_VENC_StopRecvPic(0);
    AW_MPI_SYS_UnBind(&vi,&ve);
    AW_MPI_VENC_ResetChn(0);
    AW_MPI_VENC_DestroyChn(0);
    AW_MPI_VI_DestroyVirChn(0,0);
    AW_MPI_VI_DisableVipp(0);
    AW_MPI_ISP_Stop(0);
    AW_MPI_VI_DestroyVipp(0);
    AW_MPI_SYS_Exit();
    total_dropped+=dropped;
    fprintf(stderr,"uvc: stopped sent=%u dropped=%u run=%u total_dropped=%u\n",
            sent,dropped,++sessions,total_dropped);
}

static int buffers(void)
{
    struct v4l2_format f={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT};
    f.fmt.pix=(struct v4l2_pix_format){.width=width,.height=height,.pixelformat=V4L2_PIX_FMT_MJPEG,
        .field=V4L2_FIELD_NONE,.sizeimage=CAP};
    CHECK(ioctl(fd,VIDIOC_S_FMT,&f));
    /* All modes use the same MJPEG capacity and existing mappings. */
    if(buf[0].p) return 0;
    struct v4l2_requestbuffers r={.type=f.type,.memory=V4L2_MEMORY_MMAP,.count=N};
    if(ioctl(fd,VIDIOC_REQBUFS,&r)<0) { perror("REQBUFS"); return -1; }
    if(r.count<N) return -1;
    for(unsigned i=0;i<N;i++) {
        struct v4l2_buffer b={.type=f.type,.memory=r.memory,.index=i};
        CHECK(ioctl(fd,VIDIOC_QUERYBUF,&b));
        buf[i].len=b.length;
        buf[i].p=mmap(NULL,b.length,PROT_READ|PROT_WRITE,MAP_SHARED,fd,b.m.offset);
        if(buf[i].p==MAP_FAILED) { perror("mmap"); return -1; }
    }
    return 0;
}

/* A short isochronous tail switches the V861 UDC from DMA to PIO.
 * Keep every request full (512 minus the 2-byte UVC header) using a
 * JPEG comment after JFIF. Leave all coded pixels and the EOI intact. */
static unsigned align_jpeg(uint8_t *p, unsigned size, unsigned capacity)
{
    unsigned pad=510-size%510;
    if(pad==510 || size<22 || memcmp(p,"\xff\xd8\xff\xe0\x00\x10JFIF",10)
       || p[size-2]!=0xff || p[size-1]!=0xd9) return size;
    if(pad<4) pad+=510;
    if(size+pad>capacity || size+pad>CAP) return size;
    p+=20;
    memmove(p+pad,p,size-20);
    p[0]=0xff; p[1]=0xfe;
    p[2]=(pad-2)>>8; p[3]=(pad-2)&255;
    memset(p+4,0,pad-4);
    return size+pad;
}

static int frame(void)
{
    struct v4l2_buffer b={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT,.memory=V4L2_MEMORY_MMAP};
    while(ioctl(fd,VIDIOC_DQBUF,&b)==0) {
        if(b.index>=N) return -1;
        buf[b.index].busy=0;
    }
    unsigned i=0;
    while(i<N && buf[i].busy) ++i;
    VENC_PACK_S p={0};
    VENC_STREAM_S s={.mpPack=&p,.mPackCount=1};
    if(AW_MPI_VENC_GetStream(0,&s,0)!=SUCCESS) return 0;
    unsigned size=p.mLen0+p.mLen1+p.mLen2;
    if(i==N || size==0 || size>CAP || size>buf[i].len) {
        ++dropped;
    } else {
        uint8_t *out=buf[i].p;
        if(p.mLen0) memcpy(out,p.mpAddr0,p.mLen0);
        if(p.mLen1) memcpy(out+p.mLen0,p.mpAddr1,p.mLen1);
        if(p.mLen2) memcpy(out+p.mLen0+p.mLen1,p.mpAddr2,p.mLen2);
        size=align_jpeg(out,size,buf[i].len);
        b=(struct v4l2_buffer){.type=V4L2_BUF_TYPE_VIDEO_OUTPUT,.memory=V4L2_MEMORY_MMAP,
            .index=i,.bytesused=size,.length=buf[i].len};
        /* STREAMOFF can arrive during the copy. Let the event loop drain it. */
        struct pollfd events={.fd=fd,.events=POLLPRI};
        if(done || (poll(&events,1,0)>0 && (events.revents&POLLPRI))) goto release;
        if(ioctl(fd,VIDIOC_QBUF,&b)<0) {
            if(!dropped++) perror("VIDIOC_QBUF");
        } else {
            buf[i].busy=1;
            if(++sent==1 || sent%900==0)
                fprintf(stderr,"uvc: sent=%u dropped=%u bytes=%u SOI=%02x%02x\n",sent,dropped,size,out[0],out[1]);
        }
    }
release:
    CHECK(AW_MPI_VENC_ReleaseStream(0,&s));
    return 0;
}

/* PROBE is tentative. Only COMMIT selects the next stream. */
static void control_data(const struct uvc_request_data *data)
{
    if(data->length==26 || data->length==sizeof(struct uvc_streaming_control)) {
        struct uvc_streaming_control c={0};
        memcpy(&c,data->data,data->length);
        unsigned frame=c.bFrameIndex;
        if(!frame || frame>MODE_COUNT) frame=1;
        if(pending==UVC_VS_PROBE_CONTROL) probe=frame;
        if(pending==UVC_VS_COMMIT_CONTROL) commit=frame;
    }
    pending=0;
}

static int setup(const struct usb_ctrlrequest *q)
{
    if(getenv("UVC_DEBUG"))
        fprintf(stderr,"setup %02x %02x %04x %04x %d\n",q->bRequestType,q->bRequest,q->wValue,q->wIndex,q->wLength);
    struct uvc_request_data a={.length=-EL2HLT};
    pending=0;
    unsigned selector=q->wValue>>8;
    if(q->wIndex==1 && (selector==UVC_VS_PROBE_CONTROL || selector==UVC_VS_COMMIT_CONTROL)) {
        struct uvc_streaming_control c={.bmHint=1,.bFormatIndex=1,.bFrameIndex=1,
            .dwFrameInterval=10000000/FPS,.dwMaxVideoFrameSize=CAP,.dwMaxPayloadTransferSize=512,
            .dwClockFrequency=48000000,.bmFramingInfo=3,.bPreferedVersion=1,.bMinVersion=1,.bMaxVersion=1};
        switch(q->bRequest) {
        case UVC_SET_CUR:
            if(q->wLength==26 || q->wLength==sizeof(c)) {
                pending=selector;
                a.length=q->wLength;
            }
            break;
        case UVC_GET_CUR: case UVC_GET_DEF: case UVC_GET_MIN: case UVC_GET_MAX:
            if(q->bRequest==UVC_GET_CUR)
                c.bFrameIndex=selector==UVC_VS_PROBE_CONTROL ? probe : commit;
            else if(q->bRequest==UVC_GET_MAX) c.bFrameIndex=MODE_COUNT;
            memcpy(a.data,&c,sizeof(c)); a.length=sizeof(c); break;
        case UVC_GET_RES: a.length=sizeof(c); break;
        case UVC_GET_LEN: a.length=2; a.data[0]=sizeof(c); break;
        case UVC_GET_INFO: a.length=1; a.data[0]=3; break;
        }
    } else if(!q->wIndex && selector==UVC_VC_REQUEST_ERROR_CODE_CONTROL && q->bRequest==UVC_GET_CUR) {
        a.length=1;
    }
    if(ioctl(fd,UVCIOC_SEND_RESPONSE,&a)<0) perror("UVC response");
    return 0;
}

int main(int argc,char **argv)
{
    if(argc!=2) return 2;
    signal(SIGTERM,quit); signal(SIGINT,quit);
    fd=open(argv[1],O_RDWR|O_NONBLOCK);
    if(fd<0) { perror(argv[1]); return 1; }
    for(unsigned t=UVC_EVENT_FIRST;t<=UVC_EVENT_LAST;t++) {
        struct v4l2_event_subscription sub={.type=t};
        CHECK(ioctl(fd,VIDIOC_SUBSCRIBE_EVENT,&sub));
    }

    fprintf(stderr,"uvc: ready %s 720p/1080p/1440p MJPEG %d\n",argv[1],FPS);
    while(!done) {
        /* Never block USB control traffic behind the next encoded frame. */
        struct pollfd p[]={{.fd=fd,.events=POLLPRI},{.fd=encfd,.events=POLLIN}};
        int n=poll(p,2,500);
        if(n<0 && errno==EINTR) continue;
        if(n<0 || (p[0].revents&(POLLHUP|POLLNVAL))) break;
        if(p[0].revents&POLLPRI) {
            struct v4l2_event ev;
            if(ioctl(fd,VIDIOC_DQEVENT,&ev)<0) continue;
            struct uvc_event ue;
            memcpy(&ue,ev.u.data,sizeof(ue));
            switch(ev.type) {
            case UVC_EVENT_SETUP: setup(&ue.req); break;
            case UVC_EVENT_DATA: control_data(&ue.data); break;
            case UVC_EVENT_STREAMON:
                if(!active) {
                    enum v4l2_buf_type type=V4L2_BUF_TYPE_VIDEO_OUTPUT;
                    width=modes[commit-1].w;
                    height=modes[commit-1].h;
                    fprintf(stderr,"uvc: stream %ux%u %d fps\n",width,height,FPS);
                    CHECK(buffers());
                    CHECK(ioctl(fd,VIDIOC_STREAMON,&type));
                    sent=dropped=0;
                    CHECK(camera_start());
                    active=1;
                }
                break;
            case UVC_EVENT_STREAMOFF: stop(); break;
            case UVC_EVENT_DISCONNECT: stop(); probe=commit=1; pending=0; break;
            }
        } else if(p[1].revents&(POLLERR|POLLHUP|POLLNVAL)) break;
        else if(active && (p[1].revents&POLLIN) && frame()<0) break;
    }
    stop();
    close(fd);
    return done?0:1;
}
