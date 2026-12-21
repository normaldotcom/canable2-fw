//
// slcan: Parse incoming and generate outgoing slcan messages
//

#include "stm32g4xx_hal.h"
#include <string.h>
#include "can.h"
#include "error.h"
#include "printf.h"
#include "slcan.h"
#include "usbd_cdc_if.h"


// Private variables
char* fw_id = GIT_VERSION " " GIT_REMOTE "\r";


// Private methods
static uint32_t __std_dlc_code_to_hal_dlc_code(uint8_t dlc_code);
static uint8_t __hal_dlc_code_to_std_dlc_code(uint32_t hal_dlc_code);

// FIXME: Pressing enter repeats the previous TX

// Parse an incoming CAN frame into an outgoing slcan message
int32_t slcan_parse_frame(uint8_t *buf, FDCAN_RxHeaderTypeDef *frame_header, uint8_t* frame_data)
{
    // Clear buffer
    for (uint8_t j=0; j < SLCAN_MTU; j++)
        buf[j] = '\0';

    // Start building the slcan message string at idx 0 in buf[]
    uint8_t msg_idx = 0;

    // Handle classic CAN frames
    if(frame_header->FDFormat == FDCAN_CLASSIC_CAN)
    {
		// Add character for frame type
		if (frame_header->RxFrameType == FDCAN_DATA_FRAME)
		{
			buf[msg_idx] = 't';
		} else if (frame_header->RxFrameType == FDCAN_REMOTE_FRAME) {
			buf[msg_idx] = 'r';
		}
    }
    // Handle FD CAN frames
    else
    {
    	// FD doesn't support remote frames so this must be a data frame

    	// Frame with BRS enabled
    	if(frame_header->BitRateSwitch == FDCAN_BRS_ON)
    	{
    		buf[msg_idx] = 'b';
    	}
    	// Frame with BRS disabled
    	else
    	{
    		buf[msg_idx] = 'd';
    	}
    }

    // Assume standard identifier
    uint8_t id_len = SLCAN_STD_ID_LEN;
    uint32_t tmp = frame_header->Identifier;

    // Check if extended
    if (frame_header->IdType == FDCAN_EXTENDED_ID)
    {
        // Convert first char to upper case for extended frame
        buf[msg_idx] -= 32;
        id_len = SLCAN_EXT_ID_LEN;
        tmp = frame_header->Identifier;
    }
    msg_idx++;

    // Add identifier to buffer
    for(uint8_t j = id_len; j > 0; j--)
    {
        // Add nibble to buffer
        buf[j] = (tmp & 0xF);
        tmp = tmp >> 4;
        msg_idx++;
    }

    // Add DLC to buffer
    buf[msg_idx++] = __hal_dlc_code_to_std_dlc_code(frame_header->DataLength);
    int8_t bytes = hal_dlc_code_to_bytes(frame_header->DataLength);

    // Check bytes value
    if(bytes < 0)
    	return -1;
    if(bytes > 64)
    	return -1;

    // Add data bytes
    for (uint8_t j = 0; j < bytes; j++)
    {
        buf[msg_idx++] = (frame_data[j] >> 4);
        buf[msg_idx++] = (frame_data[j] & 0x0F);
    }

    // Convert to ASCII (2nd character to end)
    for (uint8_t j = 1; j < msg_idx; j++)
    {
        if (buf[j] < 0xA) {
            buf[j] += 0x30;
        } else {
            buf[j] += 0x37;
        }
    }

    // Add CR for slcan EOL
    buf[msg_idx++] = '\r';

    // Return string length
    return msg_idx;
}


// Validate an incoming control-only SLCAN command without side effects.
int32_t slcan_validate_str(uint8_t *buf, uint8_t len)
{
    if (buf == NULL || len == 0)
        return -1;

    switch (buf[0])
    {
        case 'O': case 'C': case 'V': case 'E':
            return (len == 1) ? 0 : -1;

        case 'S':
            if (len != 2 || buf[1] < '0' || buf[1] > '9')
                return -1;
            return ((buf[1] - '0') < CAN_BITRATE_INVALID) ? 0 : -1;

        case 'Y':
            return (len == 2 && (buf[1] == '2' || buf[1] == '5')) ? 0 : -1;

        case 'M':
            return (len == 2 && buf[1] == '1') ? 0 : -1;

        case 'A':
            return (len == 2 && buf[1] == '0') ? 0 : -1;

        case 'T': case 't': case 'r': case 'R':
        case 'd': case 'D': case 'b': case 'B':
        case 'X':
        default:
            return -1;
    }
}


// Execute a validated control-only SLCAN command.
int32_t slcan_execute_str(uint8_t *buf, uint8_t len)
{
    if (slcan_validate_str(buf, len) != 0)
        return -1;

    uint8_t arg = (len == 2) ? (uint8_t)(buf[1] - '0') : 0;

    switch (buf[0])
    {
        case 'O':
        {
            if (can_enable())
            {
                uint8_t response[] = "CAN OPEN OK\r";
                cdc_transmit(response, sizeof(response) - 1U);
                return 0;
            }
            else
            {
                uint8_t response[] = "CAN OPEN FAIL\r";
                cdc_transmit(response, sizeof(response) - 1U);
                return -1;
            }
        }
        case 'C': return can_disable() ? 0 : -1;
        case 'S':
            return can_set_bitrate((enum can_bitrate)arg) ? 0 : -1;
        case 'Y':
            return can_set_data_bitrate(
                arg == 2 ? CAN_DATA_BITRATE_2M : CAN_DATA_BITRATE_5M
            ) ? 0 : -1;
        case 'M':
            can_set_silent(1);
            return 0;
        case 'A':
            can_set_autoretransmit(DISABLE);
            return 0;
        case 'V':
            cdc_transmit((uint8_t*)fw_id, strlen(fw_id));
            return 0;
        case 'E':
        {
            char errstr[64] = {0};
            snprintf_(errstr, sizeof(errstr),
                      "CANable Error Register: %X",
                      (unsigned int)error_reg());
            cdc_transmit((uint8_t*)errstr, strlen(errstr));
            return 0;
        }
        default:
            return -1;
    }
}


// Compatibility wrapper.
int32_t slcan_parse_str(uint8_t *buf, uint8_t len)
{
    return slcan_execute_str(buf, len);
}


// Convert a FDCAN_data_length_code to number of bytes in a message
int8_t hal_dlc_code_to_bytes(uint32_t hal_dlc_code)
{
	switch(hal_dlc_code)
	{
		case FDCAN_DLC_BYTES_0:
			return 0;
		case FDCAN_DLC_BYTES_1:
			return 1;
		case FDCAN_DLC_BYTES_2:
			return 2;
		case FDCAN_DLC_BYTES_3:
			return 3;
		case FDCAN_DLC_BYTES_4:
			return 4;
		case FDCAN_DLC_BYTES_5:
			return 5;
		case FDCAN_DLC_BYTES_6:
			return 6;
		case FDCAN_DLC_BYTES_7:
			return 7;
		case FDCAN_DLC_BYTES_8:
			return 8;
		case FDCAN_DLC_BYTES_12:
			return 12;
		case FDCAN_DLC_BYTES_16:
			return 16;
		case FDCAN_DLC_BYTES_20:
			return 20;
		case FDCAN_DLC_BYTES_24:
			return 24;
		case FDCAN_DLC_BYTES_32:
			return 32;
		case FDCAN_DLC_BYTES_48:
			return 48;
		case FDCAN_DLC_BYTES_64:
			return 64;
		default:
			return -1;
	}
}

// Convert a standard 0-F CANFD length code to a FDCAN_data_length_code
// TODO: make this a macro
static uint32_t __std_dlc_code_to_hal_dlc_code(uint8_t dlc_code)
{
	return (uint32_t)dlc_code << 16;
}

// Convert a FDCAN_data_length_code to a standard 0-F CANFD length code
// TODO: make this a macro
static uint8_t __hal_dlc_code_to_std_dlc_code(uint32_t hal_dlc_code)
{
	return hal_dlc_code >> 16;
}


