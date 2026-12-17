#!/usr/bin/env python3
"""SDL2 preview of the C PDM encoder/RC decoder. Optional 48k mono PCM16 WAV."""
import argparse
import ctypes as c
import ctypes.util
import pathlib
import struct
import wave
import time

W,H=320,240
def run():
    p=argparse.ArgumentParser()
    p.add_argument('--wav',type=pathlib.Path)
    p.add_argument('--frames',type=int,default=0,help='exit after N frames (CI)')
    p.add_argument('--mode',type=int,choices=range(4),default=1)
    p.add_argument('--library',default=str(pathlib.Path(__file__).parent/'build/libmod2video.so'))
    a=p.parse_args()
    lib=c.CDLL(a.library)
    lib.preview_init()
    lib.preview_frame.argtypes=[c.POINTER(c.c_int16),c.c_uint,c.c_uint,c.c_uint,c.POINTER(c.c_uint8)]
    sdl=c.CDLL(ctypes.util.find_library('SDL2') or 'libSDL2-2.0.so.0')
    def bind(name,restype,*args):
        f=getattr(sdl,name);f.restype=restype;f.argtypes=args;return f
    ptr=c.c_void_p; i=c.c_int; u=c.c_uint32
    init=bind('SDL_Init',i,u); quit_sdl=bind('SDL_Quit',None)
    error=bind('SDL_GetError',c.c_char_p)
    window=bind('SDL_CreateWindow',ptr,c.c_char_p,i,i,i,i,u)
    renderer=bind('SDL_CreateRenderer',ptr,ptr,i,u)
    texture=bind('SDL_CreateTexture',ptr,ptr,u,i,i,i)
    update=bind('SDL_UpdateTexture',i,ptr,ptr,ptr,i)
    clear=bind('SDL_RenderClear',i,ptr)
    copy=bind('SDL_RenderCopy',i,ptr,ptr,ptr,ptr)
    present=bind('SDL_RenderPresent',None,ptr)
    poll=bind('SDL_PollEvent',i,ptr)
    destroy_tex=bind('SDL_DestroyTexture',None,ptr)
    destroy_ren=bind('SDL_DestroyRenderer',None,ptr)
    destroy_win=bind('SDL_DestroyWindow',None,ptr)
    if init(0x20):raise RuntimeError(error())
    win=ren=tex=None
    try:
        win=window(b'MOD2 Video - PDM CVBS',0x2fff0000,0x2fff0000,640,480,0)
        if not win:raise RuntimeError(error())
        ren=renderer(win,-1,0)
        if not ren:raise RuntimeError(error())
        tex=texture(ren,0x16362004,1,W,H) # SDL_PIXELFORMAT_ARGB8888
        if not tex:raise RuntimeError(error())
        audio=(c.c_int16*2048)(); gray=(c.c_uint8*(W*H))(); rgba=(u*(W*H))()
        samples=None
        if a.wav:
            with wave.open(str(a.wav),'rb') as f:
                if (f.getnchannels(),f.getsampwidth(),f.getframerate())!=(1,2,48000):
                    raise ValueError('WAV must be mono 16-bit PCM 48000 Hz')
                raw=f.readframes(f.getnframes())
                samples=struct.unpack('<%dh'%(len(raw)//2),raw)
                if not samples:raise ValueError('empty WAV')
        # Triangle-wave test signal, integer-only.
        pos=0;mode=a.mode;event=c.create_string_buffer(64);frame=0
        running=True
        while running and (not a.frames or frame<a.frames):
            start=time.monotonic()
            while poll(event):
                typ=struct.unpack_from('I',event.raw)[0]
                if typ==0x100:running=False
                if typ==0x300:
                    key=struct.unpack_from('i',event.raw,20)[0]
                    if key==27:running=False
                    elif 48<=key<=51:mode=key-48
            for j in range(2048):
                k=pos+j
                audio[j]=samples[k%len(samples)] if samples else (min(k%109,109-k%109)*900-24000)
            pos+=800
            lib.preview_frame(audio,mode,2048,2048,gray)
            for j,v in enumerate(gray):rgba[j]=0xff000000 | v*0x010101
            if update(tex,None,rgba,W*4) or clear(ren) or copy(ren,tex,None,None):
                raise RuntimeError(error())
            present(ren);frame+=1
            time.sleep(max(0,1/60-(time.monotonic()-start)))
        print(f'SDL2 preview rendered {frame} frame(s)')
    finally:
        if tex:destroy_tex(tex)
        if ren:destroy_ren(ren)
        if win:destroy_win(win)
        quit_sdl()
if __name__=='__main__':run()
