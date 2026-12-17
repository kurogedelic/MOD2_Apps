#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "hardware/regs/adc.h"
#include "cvbs.pio.h"
#include "render.h"
#include <string.h>

#define VIDEO_PIN 1
#define BUTTON_PIN 6
#define TRIGGER_PIN 7
#define FREEZE_PIN 0
#define LED_PIN 5
#define CAP_BLOCK 256
#define RING 4096
#ifndef MOD2_BIAS
#define MOD2_BIAS 1937
#endif
static Frame frames[2];
static volatile unsigned front, pending, video_epoch;
static uint32_t lines[2][WORDS];
static int vd[2], ad[2];
static unsigned next_line=2;
static volatile uint32_t video_missed, adc_missed;
static PIO pio=pio0;
static unsigned sm;
static uint16_t input[2][CAP_BLOCK*3];
static int16_t ring[RING];
static volatile uint32_t sample_count;
static volatile unsigned pot1=2048,pot2=2048;
static volatile bool trigger_pending, triggered_mode;
static bool trigger_idle, freeze_idle;
static FFTWork fft0,fft1;
static int16_t fft_job[FFT_N];
static uint32_t result0[FFT_BINS],result1[FFT_BINS],latest[FFT_BINS];
static RenderState renderer;
static int16_t snapshot[FFT_N*2];
static volatile uint32_t job_seq, done_seq;
static bool outstanding;

/* Core 0. DMA chains autonomously to the next line; the IRQ refills
   the just-consumed buffer while the other one is on the wire. */
static void __not_in_flash_func(video_irq)(void){
    uint32_t mask=(1u<<vd[0])|(1u<<vd[1]);
    uint32_t flags=dma_hw->ints0&mask;
    dma_hw->ints0=flags;
    if(flags==mask){video_missed++;return;} /* fatal stream loss; debugger visibility */
    for(unsigned i=0;i<2;i++)if(flags&(1u<<vd[i])){
        unsigned l=next_line;
        if(l==0){
            if(pending){__dmb();front^=1;__dmb();pending=0;}
            video_epoch++;
        }
        video_line(lines[i],l,l>=ACTIVE_LINE?frames[front][l-ACTIVE_LINE]:NULL);
        next_line=(l+1)%LINES;
        dma_channel_set_read_addr(vd[i],lines[i],false);
        dma_channel_set_trans_count(vd[i],WORDS,false);
    }
}
static void video_start(void){
    sm=pio_claim_unused_sm(pio,true);
    unsigned offset=pio_add_program(pio,&cvbs_pdm_program);
    pio_gpio_init(pio,VIDEO_PIN);
    gpio_set_slew_rate(VIDEO_PIN,GPIO_SLEW_RATE_FAST);
    gpio_set_drive_strength(VIDEO_PIN,GPIO_DRIVE_STRENGTH_12MA);
    pio_sm_set_consecutive_pindirs(pio,sm,VIDEO_PIN,1,true);
    pio_sm_config c=cvbs_pdm_program_get_default_config(offset);
    sm_config_set_out_pins(&c,VIDEO_PIN,1);
    sm_config_set_out_shift(&c,true,true,32);
    sm_config_set_fifo_join(&c,PIO_FIFO_JOIN_TX);
    #if PICO_RP2040
    sm_config_set_clkdiv_int_frac(&c,1,171); /* ~74.94 MHz, fractional jitter */
#else
    sm_config_set_clkdiv_int_frac(&c,2,0);
#endif
    pio_sm_init(pio,sm,offset,&c);
    for(unsigned i=0;i<2;i++)vd[i]=dma_claim_unused_channel(true);
    for(unsigned i=0;i<2;i++){
        video_line(lines[i],i,NULL);
        dma_channel_config cfg=dma_channel_get_default_config(vd[i]);
        channel_config_set_transfer_data_size(&cfg,DMA_SIZE_32);
        channel_config_set_read_increment(&cfg,true);
        channel_config_set_write_increment(&cfg,false);
        channel_config_set_dreq(&cfg,pio_get_dreq(pio,sm,true));
        channel_config_set_chain_to(&cfg,vd[i^1]);
        channel_config_set_high_priority(&cfg,true);
        dma_channel_configure(vd[i],&cfg,&pio->txf[sm],lines[i],WORDS,false);
        dma_channel_set_irq0_enabled(vd[i],true);
    }
    irq_set_exclusive_handler(DMA_IRQ_0,video_irq);
    irq_set_priority(DMA_IRQ_0,0);
    irq_set_enabled(DMA_IRQ_0,true);
    dma_start_channel_mask(1u<<vd[0]);
    pio_sm_set_enabled(pio,sm,true);
}

/* Core 1. Round-robin ADC order is GP26, GP27, GP28. DMA block size is
   divisible by three. FIFO error is fatal for channel alignment. */
static void __not_in_flash_func(adc_irq)(void){
    uint32_t mask=(1u<<ad[0])|(1u<<ad[1]);
    uint32_t flags=dma_hw->ints1&mask;
    dma_hw->ints1=flags;
    if(flags==mask || (adc_hw->fcs & ADC_FCS_OVER_BITS)){
        adc_missed++;adc_run(false);return;
    }
    for(unsigned i=0;i<2;i++)if(flags&(1u<<ad[i])){
        unsigned a=0,b=0;uint32_t n=sample_count;
        for(unsigned k=0;k<CAP_BLOCK;k++){
            if((input[i][3*k]|input[i][3*k+1]|input[i][3*k+2])&0x8000u){
                adc_missed++;adc_run(false);return;
            }
            a+=input[i][3*k]&4095u;b+=input[i][3*k+1]&4095u;
            int32_t v=((int32_t)(input[i][3*k+2]&4095u)-MOD2_BIAS)*16;
            ring[(n+k)&(RING-1)]=(int16_t)(v>32767?32767:v< -32768?-32768:v);
        }
        sample_count=n+CAP_BLOCK;
        pot1=a/CAP_BLOCK;pot2=b/CAP_BLOCK;
        dma_channel_set_write_addr(ad[i],input[i],false);
        dma_channel_set_trans_count(ad[i],CAP_BLOCK*3,false);
    }
}
static void adc_start(void){
    adc_init();
    for(unsigned p=26;p<=28;p++)adc_gpio_init(p);
    adc_select_input(0);adc_set_round_robin(7);
    /* 48 MHz/(1+332.333...) = 144k conversions/s, 48k per input.
       Write the ADC's 16.8 divider directly:
       332+85/256 gives ~48000.19 samples/s/ch. */
    adc_hw->div=(332u<<8)|85u;
    adc_fifo_setup(true,true,1,true,false);
    adc_fifo_drain();
    for(unsigned i=0;i<2;i++)ad[i]=dma_claim_unused_channel(true);
    for(unsigned i=0;i<2;i++){
        dma_channel_config cfg=dma_channel_get_default_config(ad[i]);
        channel_config_set_transfer_data_size(&cfg,DMA_SIZE_16);
        channel_config_set_read_increment(&cfg,false);
        channel_config_set_write_increment(&cfg,true);
        channel_config_set_dreq(&cfg,DREQ_ADC);
        channel_config_set_chain_to(&cfg,ad[i^1]);
        dma_channel_configure(ad[i],&cfg,input[i],&adc_hw->fifo,CAP_BLOCK*3,false);
        dma_channel_set_irq1_enabled(ad[i],true);
    }
    irq_set_exclusive_handler(DMA_IRQ_1,adc_irq);
    irq_set_enabled(DMA_IRQ_1,true);
    dma_start_channel_mask(1u<<ad[0]);
    adc_run(true);
}
static void gate_irq(uint gpio,uint32_t events){
    (void)events;
    if(gpio==TRIGGER_PIN && gpio_get(gpio)!=trigger_idle){
        trigger_pending=true;triggered_mode=true;
    }
}
static uint32_t take_snapshot(void){
    uint32_t saved=save_and_disable_interrupts();
    uint32_t n=sample_count;
    if(n>=FFT_N*2)for(unsigned i=0;i<FFT_N*2;i++)snapshot[i]=ring[(n-FFT_N*2+i)&(RING-1)];
    restore_interrupts(saved);
    return n;
}
static void core1(void){
    adc_start();
    gpio_set_irq_enabled_with_callback(TRIGGER_PIN,GPIO_IRQ_EDGE_RISE|GPIO_IRQ_EDGE_FALL,true,gate_irq);
    unsigned mode=MODE_PATTERN,last_epoch=0,job=0,last_result=0;
    uint32_t last_fft=0, button_time=0, n=0;
    bool button_down=false;
    while(true){
        if(sample_count!=n)n=take_snapshot();
        if(outstanding && done_seq==job_seq){
            __dmb();
            if(job_seq>last_result){memcpy(latest,result0,sizeof latest);last_result=job_seq;}
            outstanding=false;
        }
        if(n>=FFT_N*2 && n-last_fft>=FFT_N/2){
            last_fft=n;job++;
            if((job&1u)==0 && !outstanding){
                memcpy(fft_job,snapshot+FFT_N,sizeof fft_job);
                __dmb();job_seq=job;outstanding=true;
            }else{
                fft_q15(snapshot+FFT_N,result1,&fft1);
                memcpy(latest,result1,sizeof latest);last_result=job;
            }
        }
        uint32_t now=time_us_32();
        bool down=!gpio_get(BUTTON_PIN);
        if(down&&!button_down && (uint32_t)(now-button_time)>200000){
            mode=(mode+1)%MODE_COUNT;triggered_mode=false;
            button_time=now;
        }
        button_down=down;
        if(n>=FFT_N*2 && video_epoch!=last_epoch && !pending){
            last_epoch=video_epoch;
            uint32_t saved=save_and_disable_interrupts();
            bool draw=!triggered_mode||trigger_pending;
            trigger_pending=false;
            restore_interrupts(saved);
            if(gpio_get(FREEZE_PIN)==freeze_idle && draw){
                __dmb();
                render(frames[front^1],&renderer,mode,snapshot,FFT_N*2,pot1,pot2,latest);
                __dmb();pending=1;
            }
        }
        sleep_us(100);
    }
}
int main(void){
#if PICO_RP2040
    set_sys_clock_khz(125000,true);
#else
    set_sys_clock_khz(150000,true);
#endif
    gpio_init(BUTTON_PIN);gpio_pull_up(BUTTON_PIN);
    gpio_init(TRIGGER_PIN);gpio_init(FREEZE_PIN);
    gpio_init(LED_PIN);gpio_set_dir(LED_PIN,GPIO_OUT);gpio_put(LED_PIN,0);
    sleep_ms(10);
    trigger_idle=gpio_get(TRIGGER_PIN);freeze_idle=gpio_get(FREEZE_PIN);
    video_init();video_pattern(frames[0]);
    video_start();
    multicore_launch_core1(core1);
    uint32_t seen=0;
    while(true){
        uint32_t seq=job_seq;
        if(seq!=seen){
            __dmb();
            fft_q15(fft_job,result0,&fft0);
            __dmb();done_seq=seq;seen=seq;
        }
        tight_loop_contents();
    }
}
