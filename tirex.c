#include "pico/stdlib.h"
#include "stdio.h"
#include "pico/binary_info.h"
#include "pico/bootrom.h"
#include "pico/time.h"
#include "math.h"
#include "hardware/pwm.h"
#include "hardware/flash.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/flash.h" // for the flash erasing and writing
#include "hardware/sync.h" // for the interrupts
#include <string.h>

#define FLASH_TARGET_OFFSET (512 * 1024) // choosing to start at 512K
#define FLASH_FILESYSTEM_SIZE (2048*1024) // 2MB



bi_decl(bi_program_feature_group(0x1111, 0, "LED Configuration"));
bi_decl(bi_ptr_int32(0x1111, 0, LED_TYPE, 0));
bi_decl(bi_ptr_int32(0x1111, 0, LED_PIN, PICO_DEFAULT_LED_PIN));

static uint bzsPwmSlice;
static uint i;
static absolute_time_t last_pulse = {0};
static uint hvgPwmSlice;
static bool df = false;
bool get_bootsel_button(void);

int addr;
int32_t first_empty_page = -1;

struct logpacket {
  float timestamp;
  float instant_cpm;
  float raw_baro;
};

struct logpacket logPacket;

void createlog(float timestamp, float cpm, float baro) {
    logPacket.timestamp = timestamp;
    logPacket.instant_cpm = cpm;
    logPacket.raw_baro = baro;
}
void flashtest(){
    int32_t page = 0;
    int *p;
    while (page < FLASH_FILESYSTEM_SIZE/FLASH_PAGE_SIZE)
    {
        addr = XIP_BASE + FLASH_TARGET_OFFSET + (page * FLASH_PAGE_SIZE);
        p = (int *)addr;
        //printf("checking page %d\n", +page);
        if( *p == -1 && first_empty_page < 0){
            first_empty_page = page;
            printf(" empty page at %d\n", +first_empty_page);
        }
        page++;
    }
}
void saveMyData() {
    uint8_t* myDataAsBytes = (uint8_t*) &logPacket;
    int myDataSize = sizeof(logPacket);
    
    int writeSize = (myDataSize / FLASH_PAGE_SIZE) + 1; // how many flash pages we're gonna need to write
    int secorCount = ((writeSize * FLASH_PAGE_SIZE) / FLASH_SECTOR_SIZE) + 1; // how many flash sectors we're gonna need to erase
        
    //printf("beep boop\n");

    uint32_t interrupts = save_and_disable_interrupts();
    flash_range_program(FLASH_TARGET_OFFSET+(first_empty_page*FLASH_PAGE_SIZE), myDataAsBytes, FLASH_PAGE_SIZE * writeSize);
    first_empty_page++;
    restore_interrupts(interrupts);
}
void readBackMyData() { 
    int i=0;
    while (i < 8191) {
            const uint8_t* page_addr = (uint8_t *)(XIP_BASE + FLASH_TARGET_OFFSET + (i * FLASH_PAGE_SIZE));
        const uint8_t* flash_target_contents = (uint8_t *)(XIP_BASE + FLASH_TARGET_OFFSET + (i * FLASH_PAGE_SIZE));        
        memcpy(&logPacket, flash_target_contents, sizeof(logPacket)); 
        printf("%f,", logPacket.timestamp);
        printf("%f,", logPacket.instant_cpm);
        printf("%f\n", logPacket.raw_baro);
        if (page_addr[i] == 0xFF) {
            break;
        }
        i++;
    } 
}

int initLED(void) {        
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    return PICO_OK;
}
int initBuzzer(void) {
    gpio_set_function(16, GPIO_FUNC_PWM);
    bzsPwmSlice = pwm_gpio_to_slice_num(16);
	pwm_set_clkdiv(bzsPwmSlice, 25);
	pwm_set_enabled(bzsPwmSlice, true);
    pwm_set_chan_level(bzsPwmSlice, PWM_CHAN_A, 0);    
    return PICO_OK;
}
int inithvg (void) {
    gpio_set_function(10, GPIO_FUNC_PWM); 
    hvgPwmSlice = pwm_gpio_to_slice_num(10);  
    pwm_set_clkdiv(hvgPwmSlice, 6);       
    pwm_set_wrap(hvgPwmSlice, 2047);      
    pwm_set_chan_level(hvgPwmSlice, PWM_CHAN_A, 1260);  
    pwm_set_output_polarity(hvgPwmSlice, true, true);  
    pwm_set_enabled(hvgPwmSlice, true);  
}
void set_LED(bool led_on) {
    gpio_put(LED_PIN, led_on);
}
void set_buzzer(int duty_cycle, int wrap) {
    pwm_set_wrap(bzsPwmSlice, wrap); 
    pwm_set_chan_level(bzsPwmSlice, PWM_CHAN_A, duty_cycle); 
}
void gpio_callback(uint gpio, uint32_t events) {
        df = true;         
}
int initdetection(void) {
    gpio_init(22);
    gpio_set_dir(22, GPIO_IN);
    gpio_pull_up(22);
    gpio_set_irq_enabled_with_callback(22, GPIO_IRQ_EDGE_FALL, true, &gpio_callback);

    gpio_init(2);
    gpio_set_dir(2, GPIO_IN);
    gpio_pull_up(2);
    gpio_set_irq_enabled(2, GPIO_IRQ_EDGE_FALL, true);
}
int main() {    

    float cpm = 0.0f;
    int tc = 0;
    absolute_time_t start = get_absolute_time();

    initLED();
    initBuzzer();
    inithvg();
    initdetection();

    stdio_init_all();
    stdio_usb_init();

    flashtest();
    createlog(0.0,0,0.0);
    saveMyData();

    sleep_ms(5000);

    i=0;
    while (i < 4){
        set_LED(true);
        set_buzzer(500,999);
        sleep_ms(350);
        set_LED(false);
        set_buzzer(0,999);
        sleep_ms(350);
        i++;
    }

    readBackMyData();

    printf("Initialized\n");

    while(true){

        absolute_time_t now = get_absolute_time();
        int32_t elapsed_us = absolute_time_diff_us(start, now);
        float elapsed_ms = elapsed_us / 1000.0f;
        while (true){
            now = get_absolute_time();
            elapsed_us = absolute_time_diff_us(start, now);
            elapsed_ms = elapsed_us / 1000.0f;
            
        
            if (df) {
            df = false;
            set_buzzer(500,999);
            set_LED(true);
            if (last_pulse != 0) {
                int64_t dt_us = absolute_time_diff_us(last_pulse, now);
                float dt_min = dt_us / 60000000.0f; 
                cpm = 1.0f / dt_min;  

            }
            tc=0;
		    sleep_ms(10);
            set_LED(false);
                set_buzzer(0,999);
            last_pulse = now;
            createlog(elapsed_ms, cpm, 0.0);
            saveMyData();
            printf("%f, %.1f\n", elapsed_ms, cpm);
            }
        }
        while (true){
            //set_buzzer(500,999);
            set_LED(true);
            sleep_ms(100);
            set_LED(false);
            //set_buzzer(0,999);
            sleep_ms(100);
        }
        
        
    }

}
