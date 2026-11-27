#include "coreaudio.h"
#include <CoreAudio/CoreAudio.h>
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100
#define BLOCK 256
#define CAP 65536u
#define MASK (CAP-1)

typedef struct {
    int16_t data[CAP][2];
    atomic_uint w, r, dropped;
} Ring;
typedef struct {
    AudioQueueRef q;
    Ring raw, monitor;
    atomic_uint peak, underruns;
    float gain;
} Input;
static Input inputs[2];
static Ring mix;
static AudioQueueRef output;
static atomic_uint mix_peak, active;

static void put(Ring *r, const int16_t *src, unsigned n) {
    unsigned w=atomic_load_explicit(&r->w,memory_order_relaxed);
    unsigned rd=atomic_load_explicit(&r->r,memory_order_acquire);
    unsigned room=CAP-(w-rd), count=n<room?n:room;
    for(unsigned i=0;i<count;i++) {
        r->data[(w+i)&MASK][0]=src[2*i];
        r->data[(w+i)&MASK][1]=src[2*i+1];
    }
    atomic_store_explicit(&r->w,w+count,memory_order_release);
    if(count<n) atomic_fetch_add(&r->dropped,n-count);
}
static unsigned get(Ring *r,int16_t *dst,unsigned n) {
    unsigned rd=atomic_load_explicit(&r->r,memory_order_relaxed);
    unsigned w=atomic_load_explicit(&r->w,memory_order_acquire);
    unsigned count=n<w-rd?n:w-rd;
    for(unsigned i=0;i<count;i++) {
        dst[2*i]=r->data[(rd+i)&MASK][0];
        dst[2*i+1]=r->data[(rd+i)&MASK][1];
    }
    atomic_store_explicit(&r->r,rd+count,memory_order_release);
    return count;
}
static void peak(atomic_uint *p,const int16_t *s,unsigned n) {
    unsigned m=0;
    for(unsigned i=0;i<2*n;i++) { unsigned v=(unsigned)abs((int)s[i]); if(v>m)m=v; }
    unsigned old=atomic_load(p);
    while(old<m && !atomic_compare_exchange_weak(p,&old,m)) {}
}
static AudioStreamBasicDescription format(void) {
    AudioStreamBasicDescription f={0};
    f.mSampleRate=RATE; f.mFormatID=kAudioFormatLinearPCM;
    f.mFormatFlags=kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked;
    f.mChannelsPerFrame=2; f.mBitsPerChannel=16;
    f.mFramesPerPacket=1; f.mBytesPerFrame=4; f.mBytesPerPacket=4;
    return f;
}
static int err(OSStatus e,const char *where) {
    if(e) fprintf(stderr,"%s: CoreAudio status %d\n",where,(int)e);
    return (int)e;
}
static CFStringRef find(const char *wanted,int list) {
    AudioObjectPropertyAddress a={kAudioHardwarePropertyDevices,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMaster};
    UInt32 size=0;
    if(err(AudioObjectGetPropertyDataSize(kAudioObjectSystemObject,&a,0,NULL,&size),"device size"))return NULL;
    AudioDeviceID *ids=malloc(size); if(!ids)return NULL;
    if(err(AudioObjectGetPropertyData(kAudioObjectSystemObject,&a,0,NULL,&size,ids),"devices")){free(ids);return NULL;}
    CFStringRef result=NULL;
    for(unsigned i=0;i<size/sizeof(*ids);i++) {
        CFStringRef name=NULL; UInt32 n=sizeof(name); char buf[512]={0};
        a.mSelector=kAudioObjectPropertyName;
        if(AudioObjectGetPropertyData(ids[i],&a,0,NULL,&n,&name))continue;
        CFStringGetCString(name,buf,sizeof(buf),kCFStringEncodingUTF8); CFRelease(name);
        if(list)printf("%s\n",buf);
        else if(!strcmp(buf,wanted)) {
            a.mSelector=kAudioDevicePropertyDeviceUID; n=sizeof(result);
            if(err(AudioObjectGetPropertyData(ids[i],&a,0,NULL,&n,&result),"device UID"))result=NULL;
            break;
        }
    }
    free(ids); if(list)fflush(stdout); return result;
}
int audio_list(void){find(NULL,1);return 0;}
static int select_device(AudioQueueRef q,const char *name) {
    if(!name || !*name)return 0;
    CFStringRef uid=find(name,0);
    if(!uid){fprintf(stderr,"Device not found: %s\n",name);return -1;}
    int e=err(AudioQueueSetProperty(q,kAudioQueueProperty_CurrentDevice,&uid,sizeof(uid)),name);
    CFRelease(uid);return e;
}
static void capture(void *ctx,AudioQueueRef q,AudioQueueBufferRef b,const AudioTimeStamp *ts,UInt32 packets,const AudioStreamPacketDescription *desc) {
    (void)ts;(void)packets;(void)desc;
    Input *in=ctx; unsigned n=b->mAudioDataByteSize/4;
    if(!atomic_load(&active))return;
    put(&in->raw,b->mAudioData,n); put(&in->monitor,b->mAudioData,n);
    peak(&in->peak,b->mAudioData,n);
    if(atomic_load(&active))AudioQueueEnqueueBuffer(q,b,0,NULL);
}
static void render(void *ctx,AudioQueueRef q,AudioQueueBufferRef b) {
    (void)ctx;
    if(!atomic_load(&active))return;
    int16_t a[BLOCK*2]={0}, c[BLOCK*2]={0};
    unsigned na=get(&inputs[0].monitor,a,BLOCK), nc=get(&inputs[1].monitor,c,BLOCK);
    if(na<BLOCK)atomic_fetch_add(&inputs[0].underruns,BLOCK-na);
    if(nc<BLOCK)atomic_fetch_add(&inputs[1].underruns,BLOCK-nc);
    int16_t *s=b->mAudioData;
    for(unsigned i=0;i<BLOCK;i++) {
        float v=inputs[0].gain*((int)a[2*i]+a[2*i+1])*0.5f+inputs[1].gain*((int)c[2*i]+c[2*i+1])*0.5f;
        if(v>32767)v=32767; if(v< -32768)v=-32768;
        s[2*i]=s[2*i+1]=(int16_t)v;
    }
    b->mAudioDataByteSize=BLOCK*4;
    put(&mix,s,BLOCK);peak(&mix_peak,s,BLOCK);
    AudioQueueEnqueueBuffer(q,b,0,NULL);
}
static int setup(Input *in,const char *name) {
    AudioStreamBasicDescription f=format();
    int e=err(AudioQueueNewInput(&f,capture,in,NULL,NULL,0,&in->q),"new input");if(e)return e;
    if((e=select_device(in->q,name)))return e;
    for(int i=0;i<3;i++) {
        AudioQueueBufferRef b;
        if((e=err(AudioQueueAllocateBuffer(in->q,BLOCK*4,&b),"input buffer")))return e;
        if((e=err(AudioQueueEnqueueBuffer(in->q,b,0,NULL),"input enqueue")))return e;
    }
    return 0;
}
int audio_start(const char *a,const char *b,const char *out,float ga,float gb) {
    int e; inputs[0].gain=ga;inputs[1].gain=gb;
    if((e=setup(&inputs[0],a)) || (e=setup(&inputs[1],b)))goto fail;
    AudioStreamBasicDescription f=format();
    if((e=err(AudioQueueNewOutput(&f,render,NULL,NULL,NULL,0,&output),"new output")))goto fail;
    if((e=select_device(output,out)))goto fail;
    // Prime with silence; include these exact buffers in the mix file.
    for(int i=0;i<3;i++) {
        AudioQueueBufferRef p;
        if((e=err(AudioQueueAllocateBuffer(output,BLOCK*4,&p),"output buffer")))goto fail;
        memset(p->mAudioData,0,BLOCK*4);p->mAudioDataByteSize=BLOCK*4;
        if((e=err(AudioQueueEnqueueBuffer(output,p,0,NULL),"output enqueue")))goto fail;
        put(&mix,p->mAudioData,BLOCK);
    }
    atomic_store(&active,1);
    if((e=err(AudioQueueStart(inputs[0].q,NULL),a)))goto fail;
    if((e=err(AudioQueueStart(inputs[1].q,NULL),b)))goto fail;
    if((e=err(AudioQueueStart(output,NULL),"output start")))goto fail;
    return 0;
fail: audio_stop();return e;
}
void audio_stop(void) {
    atomic_store(&active,0);
    if(output){AudioQueueStop(output,1);AudioQueueDispose(output,1);output=NULL;}
    for(int i=0;i<2;i++)if(inputs[i].q){AudioQueueStop(inputs[i].q,1);AudioQueueDispose(inputs[i].q,1);inputs[i].q=NULL;}
}
unsigned audio_read(int t,int16_t *dst,unsigned n){return get(t==2?&mix:&inputs[t].raw,dst,n);}
unsigned audio_peak(int t){return atomic_exchange(t==2?&mix_peak:&inputs[t].peak,0);}
unsigned audio_dropped(int t){return atomic_load(t==2?&mix.dropped:&inputs[t].raw.dropped);}
unsigned audio_underruns(int t){return t==2?0:atomic_load(&inputs[t].underruns);}
