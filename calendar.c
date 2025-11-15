#include "scheduler.h"
#include <time.h>  
#include <stdint.h>  
#include <stdio.h>


int correct_time(timing *task_timing) {
    
   
    time_t now_seconds = time(NULL);
    
    
    struct tm *local_time = localtime(&now_seconds);
    if (local_time == NULL) {
    	perror("time");
        return 0;
    }
    int current_minute = local_time->tm_min;
    int current_hour = local_time->tm_hour;   
    int current_wday = local_time->tm_wday;  
    uint64_t min_decal = (1ULL << current_minute);
    int min_ok = (task_timing->MINUTES & min_decal) != 0;
    uint32_t hr_decal = (1U << current_hour);
    int hr_ok = (task_timing->HOURS & hr_decal) != 0;

    uint8_t d_decal = (1 << current_wday); 
    int d_ok = (task_timing->DAYSOFWEEK & d_decal) != 0; 
    //tous les << c'est pour décaler les bits pour tester juste après
 
    return (min_ok && hr_ok && d_ok);
}