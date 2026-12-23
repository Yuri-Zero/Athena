#include "v2.h"
#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <thread>

namespace v2 {
using Microsoft::WRL::ComPtr;
#define CHECK_MF(expr) do{HRESULT hr_=(expr);if(FAILED(hr_))return hr_;}while(0)
// Stream PCM in short buffers. The original mpegvideo MCI driver is missing on
// some 32-bit Windows installations. No global mixer settings are changed.
struct Wave {
    HWAVEOUT output=nullptr;
    struct Part{WAVEHDR header{}; std::vector<char> pcm;};
    Part ring[10];
    HANDLE done=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Wave(){
        if(output){
            waveOutReset(output);
            for(auto& p:ring) if(p.header.dwFlags&WHDR_PREPARED)
                waveOutUnprepareHeader(output,&p.header,sizeof(WAVEHDR));
            waveOutClose(output);
        }
        if(done) CloseHandle(done);
    }
};
static HRESULT streamAudio(const fs::path& path,std::atomic<bool>& stop,const char* label){
    constexpr DWORD stream=(DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    ComPtr<IMFSourceReader> src;
    ComPtr<IMFMediaType> fmt,out;
    CHECK_MF(MFCreateSourceReaderFromURL(path.c_str(),nullptr,&src));
    CHECK_MF(src->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS,FALSE));
    CHECK_MF(src->SetStreamSelection(stream,TRUE));
    CHECK_MF(MFCreateMediaType(&fmt));
    CHECK_MF(fmt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
    CHECK_MF(fmt->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));
    CHECK_MF(src->SetCurrentMediaType(stream,nullptr,fmt.Get()));
    CHECK_MF(src->GetCurrentMediaType(stream,&out));
    WAVEFORMATEX* spec=nullptr;
    UINT32 bytes=0;
    CHECK_MF(MFCreateWaveFormatExFromMFMediaType(out.Get(),&spec,&bytes));
    Wave wave;
    auto status=waveOutOpen(&wave.output,WAVE_MAPPER,spec,(DWORD_PTR)wave.done,0,CALLBACK_EVENT);
    CoTaskMemFree(spec);
    if(status!=MMSYSERR_NOERROR) return HRESULT_FROM_WIN32(status);
    unsigned count=0;
    while(!stop){
        ComPtr<IMFSample> sample;
        DWORD flags=0;
        CHECK_MF(src->ReadSample(stream,0,nullptr,&flags,nullptr,&sample));
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
        if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) return E_FAIL;
        if(!sample) continue;
        auto& p=wave.ring[count%std::size(wave.ring)];
        auto& header=p.header;
        if(header.dwFlags&WHDR_PREPARED){
            while(!stop && waveOutUnprepareHeader(wave.output,&header,sizeof header)==WAVERR_STILLPLAYING)
                WaitForSingleObject(wave.done,12);
            if(stop) break;
            header={};
        }
        ComPtr<IMFMediaBuffer> buffer;
        CHECK_MF(sample->ConvertToContiguousBuffer(&buffer));
        DWORD size=0;
        CHECK_MF(buffer->GetCurrentLength(&size));
        if(!size) continue;
        p.pcm.resize(size);
        BYTE* ptr=nullptr;
        CHECK_MF(buffer->Lock(&ptr,nullptr,nullptr));
        memcpy(p.pcm.data(),ptr,size);
        buffer->Unlock();
        header.lpData=p.pcm.data();
        header.dwBufferLength=size;
        if(waveOutPrepareHeader(wave.output,&header,sizeof header)!=MMSYSERR_NOERROR ||
           waveOutWrite(wave.output,&header,sizeof header)!=MMSYSERR_NOERROR) return E_FAIL;
        if(!count++) log("MP3 %s playback started",label);
    }
    for(auto& p:wave.ring)
        while(!stop && (p.header.dwFlags&WHDR_PREPARED) &&
              waveOutUnprepareHeader(wave.output,&p.header,sizeof(WAVEHDR))==WAVERR_STILLPLAYING)
            WaitForSingleObject(wave.done,12);
    log("MP3 %s %s buffers=%u",label,stop?"stopped":"finished",count);
    return S_OK;
}
struct Track{
    std::thread worker;
    std::atomic<bool> stop=false;
    void play(const fs::path& path,const char* label){
        stop=true;
        if(worker.joinable()) worker.join();
        if(path.empty()) return;
        stop=false;
        worker=std::thread([this,path,label]{
            auto co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            auto hr=MFStartup(MF_VERSION);
            if(SUCCEEDED(hr)){
                try{hr=streamAudio(path,stop,label);}catch(...){hr=E_FAIL;}
                MFShutdown();
            }
            if(FAILED(hr)) log("MP3 %s error 0x%08lX",label,hr);
            if(SUCCEEDED(co)) CoUninitialize();
        });
    }
};
static Track& optionTrack=*new Track;
static Track& voiceTrack=*new Track;
void playOption(const Config& cfg,size_t index){
    if(index<cfg.options.size() && !cfg.options[index].empty())
        optionTrack.play(asset(cfg,cfg.options[index]),"option");
}
void playVoice(const fs::path& path){voiceTrack.play(path,"super");}
struct Movie {
    std::atomic<bool> stop{false};
    std::mutex lock;
    unsigned w=0,h=0;
    std::vector<BYTE> pixels;
    std::thread worker;
};
// No blocking COM shutdown during process detach.
static Movie& movie=*new Movie;
static HRESULT decode(const fs::path& path){
    constexpr DWORD stream=(DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    ComPtr<IMFAttributes> attr;
    ComPtr<IMFSourceReader> src;
    ComPtr<IMFMediaType> fmt,out;
    CHECK_MF(MFCreateAttributes(&attr,2));
    CHECK_MF(attr->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
    CHECK_MF(MFCreateSourceReaderFromURL(path.c_str(),attr.Get(),&src));
    CHECK_MF(src->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS,FALSE));
    CHECK_MF(src->SetStreamSelection(stream,TRUE));
    CHECK_MF(MFCreateMediaType(&fmt));
    CHECK_MF(fmt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
    CHECK_MF(fmt->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32));
    CHECK_MF(src->SetCurrentMediaType(stream,nullptr,fmt.Get()));
    CHECK_MF(src->GetCurrentMediaType(stream,&out));
    UINT32 w=0,h=0;
    CHECK_MF(MFGetAttributeSize(out.Get(),MF_MT_FRAME_SIZE,&w,&h));
    if(!w||!h||w>4096||h>4096) return E_INVALIDARG;
    LONG defaultPitch=-(LONG)w*4;
    out->GetUINT32(MF_MT_DEFAULT_STRIDE,(UINT32*)&defaultPitch);
    std::vector<BYTE> next(w*h*4);
    LONGLONG first=-1;
    ULONGLONG start=0;
    int frames=0;
    while(!movie.stop){
        DWORD flags=0;
        LONGLONG ts=0;
        ComPtr<IMFSample> sample;
        CHECK_MF(src->ReadSample(stream,0,nullptr,&flags,&ts,&sample));
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
        if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) return E_FAIL;
        if(!sample) continue;
        if(!frames){first=ts;start=GetTickCount64();}
        auto due=start+(ULONGLONG)std::max<LONGLONG>(0,(ts-first)/10000);
        while(!movie.stop && GetTickCount64()<due) Sleep(4);
        if(movie.stop) break;
        ComPtr<IMFMediaBuffer> buf;
        CHECK_MF(sample->ConvertToContiguousBuffer(&buf));
        ComPtr<IMF2DBuffer> plane;
        BYTE* row=nullptr;
        LONG pitch=defaultPitch;
        if(SUCCEEDED(buf.As(&plane))){
            CHECK_MF(plane->Lock2D(&row,&pitch));
        }else{
            DWORD size=0;
            CHECK_MF(buf->GetCurrentLength(&size));
            if(std::abs((long long)pitch)*h>size) return E_FAIL;
            CHECK_MF(buf->Lock(&row,nullptr,nullptr));
            if(pitch<0) row+=(-pitch)*(h-1);
        }
        bool good=std::abs((long long)pitch)>=4LL*w;
        if(good) for(UINT y=0;y<h;y++)
            memcpy(&next[y*w*4],row+(LONG)y*pitch,w*4);
        if(plane) plane->Unlock2D(); else buf->Unlock();
        if(!good) return E_FAIL;
        {
            std::lock_guard guard(movie.lock);
            movie.pixels.swap(next);movie.w=w;movie.h=h;
            if(next.empty()) next.resize(w*h*4);
        }
        if(!frames++) log("video first frame %ux%u",w,h);
    }
    log("video frames=%d",frames);
    return S_OK;
#undef CHECK_MF
}
void videoStop(){
    movie.stop=true;
    if(movie.worker.joinable()) movie.worker.join();
    std::lock_guard guard(movie.lock);
    movie.pixels.clear();
}
void videoStart(const fs::path& file){
    videoStop();
    if(file.empty()) return;
    movie.stop=false;
    movie.worker=std::thread([file](){
        auto co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        auto hr=MFStartup(MF_VERSION);
        if(SUCCEEDED(hr)){
            try{hr=decode(file);}catch(...){hr=E_FAIL;}
            MFShutdown();
        }
        if(FAILED(hr)) log("video unavailable 0x%08lX",hr);
        if(SUCCEEDED(co)) CoUninitialize();
    });
}
void videoFrame(HDC dc,const RECT& target){
    std::lock_guard guard(movie.lock);
    if(movie.pixels.empty()) return;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(movie.w),-LONG(movie.h),1,32,BI_RGB};
    StretchDIBits(dc,target.left,target.top,target.right-target.left,target.bottom-target.top,
      0,0,movie.w,movie.h,movie.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
}
}
