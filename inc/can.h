#ifndef _CAN_H
#define _CAN_H


// Classic CAN / CANFD nominal bitrates
enum can_bitrate {
    CAN_BITRATE_10K = 0,
    CAN_BITRATE_20K,
    CAN_BITRATE_50K,
    CAN_BITRATE_100K,
    CAN_BITRATE_125K,
    CAN_BITRATE_250K,
    CAN_BITRATE_500K,
    CAN_BITRATE_750K,
    CAN_BITRATE_1000K,
	CAN_BITRATE_83_3K,

	CAN_BITRATE_INVALID,
};


// CANFD bitrates
enum can_data_bitrate {
    CAN_DATA_BITRATE_2M = 2,
    CAN_DATA_BITRATE_5M = 5,

	CAN_DATA_BITRATE_INVALID,
};


// Bus state
enum can_bus_state {
    OFF_BUS,
    ON_BUS
};


// CAN transmit buffering
#define TXQUEUE_LEN 64 // Number of buffers allocated
#define TXQUEUE_DATALEN 64 // CAN DLC length of data buffers. Must be 64 for canfd.


// Cirbuf structure for CAN TX frames
typedef struct cantxbuf_
{
	uint8_t data[TXQUEUE_LEN][TXQUEUE_DATALEN]; // Data buffer
	FDCAN_TxHeaderTypeDef header[TXQUEUE_LEN]; // Header buffer
	uint16_t head; // Head pointer
	uint16_t tail; // Tail pointer
	uint8_t full; // TODO: Set this when we are full, clear when the tail moves one.
} can_txbuf_t;


// Flags in can_status_t
#define CAN_STATUS_ON_BUS        0x1 // Channel is open
#define CAN_STATUS_ERROR_WARNING 0x2 // An error counter reached 96
#define CAN_STATUS_ERROR_PASSIVE 0x4 // An error counter reached 128
#define CAN_STATUS_BUS_OFF       0x8 // Controller took itself off the bus


// Live status of the CAN controller
typedef struct can_status_
{
	uint8_t flags;
	uint8_t last_error; // Arbitration phase. 0: none, 1: stuff, 2: form, 3: no ACK, 4: bit1, 5: bit0, 6: CRC, 7: no change since last read
	uint8_t last_data_error; // Data phase of BRS frames, same codes
	uint8_t tx_errors; // Transmit error counter
	uint8_t rx_errors; // Receive error counter
	uint8_t tx_pending; // Frames accepted from USB but not transmitted yet
} can_status_t;


// Prototypes
void can_init(void);
void can_enable(void);
void can_disable(void);
void can_set_bitrate(enum can_bitrate bitrate);
void can_set_data_bitrate(enum can_data_bitrate bitrate);
void can_set_silent(uint8_t silent);
void can_set_autoretransmit(uint8_t autoretransmit);
uint32_t can_tx(FDCAN_TxHeaderTypeDef *tx_msg_header, uint8_t *tx_msg_data);
uint32_t can_rx(FDCAN_RxHeaderTypeDef *rx_msg_header, uint8_t *rx_msg_data);
void can_process(void);
void can_get_status(can_status_t *status);
void can_io_power_down(void);
uint8_t is_can_msg_pending(uint8_t fifo);
FDCAN_HandleTypeDef* can_gethandle(void);


#endif // _CAN_H
