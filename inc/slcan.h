#ifndef _SLCAN_H
#define _SLCAN_H


// Maximum rx buffer len
#define SLCAN_MTU 138 + 1 + 16 // canfd 64 frame plus \r plus some padding
#define SLCAN_STD_ID_LEN 3
#define SLCAN_EXT_ID_LEN 8

// Return codes for slcan_parse_str()
#define SLCAN_OK       0   // success: caller replies "\r"
#define SLCAN_ERROR   -1   // failure/refused: caller replies "\a"
#define SLCAN_REPLIED  1   // command already sent its own reply (V, E, ?)

// Firmware variant suffix reported by 'V'
#ifdef READONLY
#define SLCAN_FW_VARIANT "-silentfix-RO"
#else
#define SLCAN_FW_VARIANT "-silentfix"
#endif


// Prototypes
int32_t slcan_parse_frame(uint8_t *buf, FDCAN_RxHeaderTypeDef *frame_header, uint8_t* frame_data);
int32_t slcan_parse_str(uint8_t *buf, uint8_t len);

// TODO: move to helper c file
int8_t hal_dlc_code_to_bytes(uint32_t hal_dlc_code);


#endif // _SLCAN_H
