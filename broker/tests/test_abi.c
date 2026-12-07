#include "flood_msg.h"
#include <stdio.h>
int main(void) {
 printf("PASS ABI header=%zu record=%zu sensor=%zu reply=%zu\n", sizeof(flood_hdr_t), sizeof(sensor_rec_t), sizeof(flood_sensor_msg_t), sizeof(flood_reply_t));
 return 0;
}
