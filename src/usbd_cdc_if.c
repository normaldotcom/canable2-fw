#include "usbd_cdc_if.h"
#include "stm32g4xx_hal.h"
#include "slcan.h"
#include "system.h"
#include "can.h"
#include "error.h"

// Private variables
static usbrx_buf_t rxbuf = {0};
static usbtx_buf_t txbuf = {0};
static uint8_t tx_linbuf[TX_LINBUF_SIZE] = {0};
static uint8_t slcan_str[SLCAN_MTU];
static uint8_t slcan_str_index = 0;
static uint8_t slcan_discard_command = 0;
static volatile uint8_t rx_stream_discontinuity = 0;
static volatile uint8_t usb_session_reset_pending = 1U;


// Externs
extern USBD_HandleTypeDef hUsbDeviceFS;


// Private prototypes
static int8_t CDC_Init_FS(void);
static int8_t CDC_DeInit_FS(void);
static int8_t CDC_Control_FS(uint8_t cmd, uint8_t* pbuf, uint16_t length);
static int8_t CDC_Receive_FS(uint8_t* pbuf, uint32_t *Len);
void cdc_process(void);


USBD_CDC_ItfTypeDef USBD_Interface_fops_FS =
{
  CDC_Init_FS,
  CDC_DeInit_FS,
  CDC_Control_FS,
  CDC_Receive_FS
};


// Initializes the CDC media low layer over the FS USB IP
static int8_t CDC_Init_FS(void)
{
	usb_session_reset_pending = 1U;

	if (USBD_CDC_SetTxBuffer(&hUsbDeviceFS, tx_linbuf, 0) != USBD_OK)
		return USBD_FAIL;
	if (USBD_CDC_SetRxBuffer(&hUsbDeviceFS, rxbuf.buf[rxbuf.head]) != USBD_OK)
		return USBD_FAIL;
	return USBD_OK;
}


// DeInitializes the CDC media low layer
static int8_t CDC_DeInit_FS(void)
{
	usb_session_reset_pending = 1U;
	return USBD_OK;
}

/**
  * @brief  Manage the CDC class requests
  * @param  cmd: Command code
  * @param  pbuf: Buffer containing command data (request parameters)
  * @param  length: Number of data to be sent (in bytes)
  * @retval Result of the operation: USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_Control_FS(uint8_t cmd, uint8_t* pbuf, uint16_t length)
{
  /* USER CODE BEGIN 5 */
  switch(cmd)
  {
    case CDC_SEND_ENCAPSULATED_COMMAND:

    break;

    case CDC_GET_ENCAPSULATED_RESPONSE:

    break;

    case CDC_SET_COMM_FEATURE:

    break;

    case CDC_GET_COMM_FEATURE:

    break;

    case CDC_CLEAR_COMM_FEATURE:

    break;

  /*******************************************************************************/
  /* Line Coding Structure                                                       */
  /*-----------------------------------------------------------------------------*/
  /* Offset | Field       | Size | Value  | Description                          */
  /* 0      | dwDTERate   |   4  | Number |Data terminal rate, in bits per second*/
  /* 4      | bCharFormat |   1  | Number | Stop bits                            */
  /*                                        0 - 1 Stop bit                       */
  /*                                        1 - 1.5 Stop bits                    */
  /*                                        2 - 2 Stop bits                      */
  /* 5      | bParityType |  1   | Number | Parity                               */
  /*                                        0 - None                             */
  /*                                        1 - Odd                              */
  /*                                        2 - Even                             */
  /*                                        3 - Mark                             */
  /*                                        4 - Space                            */
  /* 6      | bDataBits  |   1   | Number Data bits (5, 6, 7, 8 or 16).          */
  /*******************************************************************************/
    case CDC_SET_LINE_CODING:

    break;

    case CDC_GET_LINE_CODING:
        pbuf[0] = (uint8_t)(115200);
	pbuf[1] = (uint8_t)(115200 >> 8);
	pbuf[2] = (uint8_t)(115200 >> 16);
	pbuf[3] = (uint8_t)(115200 >> 24);
	pbuf[4] = 0; // stop bits (1)
	pbuf[5] = 0; // parity (none)
	pbuf[6] = 8; // number of bits (8)
        break;

    case CDC_SET_CONTROL_LINE_STATE:

    break;

    case CDC_SEND_BREAK:

    break;

  default:
    break;
  }

  return (USBD_OK);
  /* USER CODE END 5 */
}

/**
  * @brief  Data received over USB OUT endpoint are sent over CDC interface
  *         through this function.
  *
  *         @note
  *         This function will block any OUT packet reception on USB endpoint
  *         untill exiting this function. If you exit this function before transfer
  *         is complete on CDC interface (ie. using DMA controller) it will result
  *         in receiving more data while previous ones are still not sent.
  *
  * @param  Buf: Buffer of data to be received
  * @param  Len: Number of data received (in bytes)
  * @retval Result of the operation: USBD_OK if all operations are OK else USBD_FAIL
  */


static int8_t cdc_rearm_rx(void)
{
        if (USBD_CDC_SetRxBuffer(&hUsbDeviceFS, rxbuf.buf[rxbuf.head]) != USBD_OK ||
            USBD_CDC_ReceivePacket(&hUsbDeviceFS) != USBD_OK)
        {
                rx_stream_discontinuity = 1;
                error_assert(ERR_USB_RX_REARM);
                return USBD_FAIL;
        }

        return USBD_OK;
}


static int8_t CDC_Receive_FS(uint8_t* Buf, uint32_t *Len)
{
	if (usb_session_reset_pending)
	{
		if (cdc_rearm_rx() != USBD_OK)
			return USBD_FAIL;
		return USBD_OK;
	}

        if (Buf == NULL || Len == NULL || *Len > RX_BUF_SIZE ||
            Buf != rxbuf.buf[rxbuf.head])
        {
                rx_stream_discontinuity = 1;
                rxbuf.tail = rxbuf.head;
                if (cdc_rearm_rx() != USBD_OK)
                        return USBD_FAIL;
                return USBD_OK;
        }

	// Check for overflow!
	// If when we increment the head we're going to hit the tail
	// (if we're filling the last spot in the queue)
	// FIXME: Use a "full" variable instead of wasting one
	// spot in the cirbuf as we are doing now
	if( ((rxbuf.head + 1) % NUM_RX_BUFS) == rxbuf.tail)
	{
		rx_stream_discontinuity = 1;
		rxbuf.tail = rxbuf.head;
		error_assert(ERR_FULLBUF_USBRX);

		// Listen again on the same buffer. Old data will be overwritten.
                if (cdc_rearm_rx() != USBD_OK)
                        return USBD_FAIL;
		return USBD_OK;
	}
	else
	{
		// Save off length
		rxbuf.msglen[rxbuf.head] = *Len;
		rxbuf.head = (rxbuf.head + 1) % NUM_RX_BUFS;

		// Start listening on next buffer. Previous buffer will be processed in main loop.
                if (cdc_rearm_rx() != USBD_OK)
                        return USBD_FAIL;
	    return (USBD_OK);
	}
}


// Process incoming and outgoing USB-CDC data
void cdc_process(void)
{
        uint8_t reset_session = 0U;
        uint32_t tx_primask = __get_PRIMASK();
        __disable_irq();

        if (usb_session_reset_pending)
        {
                usb_session_reset_pending = 0U;
                rxbuf.tail = rxbuf.head;
                txbuf.tail = txbuf.head;
                rx_stream_discontinuity = 0U;
                reset_session = 1U;
        }

        USBD_CDC_HandleTypeDef *hcdc =
            (USBD_CDC_HandleTypeDef *)hUsbDeviceFS.pClassData;

        if (!reset_session && hcdc != NULL && hcdc->TxState == 0U)
        {
                uint16_t linbuf_ctr = 0U;
                uint32_t next_tail = txbuf.tail;

                while (next_tail != txbuf.head && linbuf_ctr < TX_LINBUF_SIZE)
                {
                        tx_linbuf[linbuf_ctr++] = txbuf.data[next_tail];
                        next_tail = (next_tail + 1U) % USBTXQUEUE_LEN;
                }

                if (linbuf_ctr > 0U &&
                    USBD_CDC_SetTxBuffer(&hUsbDeviceFS, tx_linbuf, linbuf_ctr) == USBD_OK &&
                    USBD_CDC_TransmitPacket(&hUsbDeviceFS) == USBD_OK)
                {
                        txbuf.tail = next_tail;
                }
        }

        __set_PRIMASK(tx_primask);

        if (reset_session)
        {
                slcan_str_index = 0U;
                slcan_discard_command = 0U;
                (void)can_disable();
                return;
        }

        uint8_t rx_packet[RX_BUF_SIZE];
        uint32_t rx_len = 0U;
        uint8_t have_packet = 0U;
        uint8_t discontinuity = 0U;

        uint32_t rx_primask = __get_PRIMASK();
        __disable_irq();

        if (rx_stream_discontinuity)
        {
                discontinuity = 1U;
                rx_stream_discontinuity = 0U;
        }

        if (rxbuf.tail != rxbuf.head)
        {
                rx_len = rxbuf.msglen[rxbuf.tail];
                if (rx_len <= RX_BUF_SIZE)
                {
                        for (uint32_t i = 0U; i < rx_len; i++)
                                rx_packet[i] = rxbuf.buf[rxbuf.tail][i];
                        have_packet = 1U;
                }
                else
                {
                        discontinuity = 1U;
                }

                rxbuf.tail = (rxbuf.tail + 1U) % NUM_RX_BUFS;
        }

        __set_PRIMASK(rx_primask);

        if (discontinuity)
        {
                slcan_str_index = 0U;
                slcan_discard_command = 1U;
        }

        if (have_packet)
        {
                for (uint32_t i = 0U; i < rx_len; i++)
                {
                        if (usb_session_reset_pending)
                                break;

                        if (rx_packet[i] == '\r')
                        {
                                if (slcan_discard_command)
                                        slcan_discard_command = 0U;
                                else if (slcan_str_index > 0U)
                                        slcan_parse_str(slcan_str, slcan_str_index);

                                slcan_str_index = 0U;
                        }
                        else if (!slcan_discard_command)
                        {
                                if (slcan_str_index >= sizeof(slcan_str))
                                {
                                        slcan_str_index = 0U;
                                        slcan_discard_command = 1U;
                                }
                                else
                                {
                                        slcan_str[slcan_str_index++] = rx_packet[i];
                                }
                        }
                }
        }
}

// Enqueue data for transmission over USB CDC to host
void cdc_transmit(uint8_t* buf, uint16_t len)
{
    if (len == 0U)
        return;

    if (buf == NULL || len > SLCAN_MTU)
    {
        error_assert(ERR_FULLBUF_USBTX);
        return;
    }

    uint8_t overflow = 0U;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    uint32_t used = (txbuf.head + USBTXQUEUE_LEN - txbuf.tail) % USBTXQUEUE_LEN;
    uint32_t free_space = USBTXQUEUE_LEN - 1U - used;

    if (len > free_space)
    {
        overflow = 1U;
    }
    else
    {
        for (uint32_t i = 0; i < len; i++)
        {
            txbuf.data[txbuf.head] = buf[i];
            txbuf.head = (txbuf.head + 1U) % USBTXQUEUE_LEN;
        }
    }

    __set_PRIMASK(primask);

    if (overflow)
        error_assert(ERR_FULLBUF_USBTX);
}

