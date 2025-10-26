#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/flash.h" // for the flash erasing and writing
#include "hardware/sync.h" // for the interrupts
#include <string.h>

#define FLASH_TARGET_OFFSET (512 * 1024) // choosing to start at 512K
#define FLASH_FILESYSTEM_SIZE (2048*1024) // 2MB

int addr;
int32_t first_empty_page = -1;

struct logpacket {
  long timestamp;
  long instant_cpm;
  float raw_baro;
};

struct logpacket log;

void createlog(long timestamp, long cpm, float baro) {
    log.timestamp = timestamp;
    log.instant_cpm = cpm;
    log.raw_baro = baro;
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
    uint8_t* myDataAsBytes = (uint8_t*) &log;
    int myDataSize = sizeof(log);
    
    int writeSize = (myDataSize / FLASH_PAGE_SIZE) + 1; // how many flash pages we're gonna need to write
    int secorCount = ((writeSize * FLASH_PAGE_SIZE) / FLASH_SECTOR_SIZE) + 1; // how many flash sectors we're gonna need to erase
        
    printf("Programming flash target region...\n");

    uint32_t interrupts = save_and_disable_interrupts();
    flash_range_program(FLASH_TARGET_OFFSET+(first_empty_page*FLASH_PAGE_SIZE), myDataAsBytes, FLASH_PAGE_SIZE * writeSize);
    first_empty_page++;
    restore_interrupts(interrupts);

    printf("Done.\n");
}
void readBackMyData() { 
    int i=0;
    while (i < 8191) {
        const uint8_t* flash_target_contents = (uint8_t *)(XIP_BASE + FLASH_TARGET_OFFSET + (i * FLASH_PAGE_SIZE));        
        memcpy(&log, flash_target_contents, sizeof(log)); 
        printf("%ld,", log.timestamp);
        printf("%ld,", log.instant_cpm);
        printf("%f\n", log.raw_baro);
        if (log.timestamp == -1 && log.instant_cpm == -1) {
            break; 
        }
        i++;
    } 
}
int main() {    
    stdio_init_all();
    stdio_usb_init();
    flashtest();
    createlog(0,0,0.0);
    saveMyData();
    sleep_ms(5000);

    
    absolute_time_t now = get_absolute_time();
    float now_ms = now / 1000.0f;
    createlog(now_ms, 50, 0.0);
    saveMyData();
    sleep_ms(1000);
    now = get_absolute_time();
    now_ms = now / 1000.0f;
    createlog(now_ms, 50, 0.0);
    printf("%f\n", now_ms);
    saveMyData();
    readBackMyData();
}
