//
// can: initializes and provides methods to interact with the CAN peripheral
//

#include "stm32g4xx_hal.h"
#include "slcan.h"
#include "usbd_cdc_if.h"
#include "can.h"
#include "led.h"
#include "error.h"
#include "system.h"


// Private variables
static FDCAN_HandleTypeDef can_handle;
//static FDCAN_FilterTypeDef filter;
static uint32_t prescaler;
static uint32_t data_prescaler;
static enum can_bus_state bus_state;
static uint8_t can_autoretransmit = DISABLE;

#define CAN_STATE_VERIFY_TIMEOUT_MS 20U

static uint8_t can_verify_state(HAL_FDCAN_StateTypeDef expected_hal_state,
                                uint32_t required_set,
                                uint32_t required_clear)
{
    uint32_t tickstart = HAL_GetTick();

    do
    {
        uint32_t cccr = can_handle.Instance->CCCR;

        if (can_handle.State == expected_hal_state &&
            (cccr & required_set) == required_set &&
            (cccr & required_clear) == 0U)
        {
            return 1U;
        }
    }
    while ((HAL_GetTick() - tickstart) < CAN_STATE_VERIFY_TIMEOUT_MS);

    return 0U;
}


// Initialize CAN peripheral settings, but don't actually start the peripheral
void can_init(void)
{
    // Initialize GPIO for CAN transceiver 
    GPIO_InitTypeDef GPIO_InitStruct;
    __HAL_RCC_FDCAN_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();


    // Hold CAN transceiver TXD recessive (HIGH) independently of FDCAN.
    // Preload the output latch before configuring PB9 as a GPIO output.
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_9, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, 0); // CAN Standby - turn standby off (hw pull hi)


    GPIO_InitStruct.Pin = GPIO_PIN_13;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, 1); // CAN IO power


    // PB8 remains FDCAN1 receive.
    GPIO_InitStruct.Pin = GPIO_PIN_8;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF9_FDCAN1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);


    // Initialize default CAN filter configuration
    /*filter.FilterIdHigh = 0;
    filter.FilterIdLow = 0;
    filter.FilterMaskIdHigh = 0;
    filter.FilterMaskIdLow = 0;
    filter.FilterFIFOAssignment = CAN_RX_FIFO0;
    filter.FilterBank = 0;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterActivation = ENABLE;*/


    // default to NMEA 2000 nominal bitrate: 250 kbit/s
    can_set_bitrate(CAN_BITRATE_250K);
    can_set_data_bitrate(CAN_DATA_BITRATE_2M);
    can_handle.Instance = FDCAN1;
    bus_state = OFF_BUS;
}


// Start the CAN peripheral
uint8_t can_enable(void)
{
    if (bus_state == OFF_BUS || bus_state == CAN_FAULT)
    {
        can_handle.Init.ClockDivider = FDCAN_CLOCK_DIV1; // 144Mhz
        can_handle.Init.FrameFormat = FDCAN_FRAME_CLASSIC;


    	//can_handle.Init.Prescaler = prescaler;
        can_handle.Init.Mode = FDCAN_MODE_BUS_MONITORING;
    	can_handle.Init.AutoRetransmission = can_autoretransmit;
        can_handle.Init.TransmitPause = DISABLE; // emz
        can_handle.Init.ProtocolException = DISABLE; // emz

        can_handle.Init.NominalPrescaler = prescaler; // 170mhz base clock
    	can_handle.Init.NominalSyncJumpWidth = 1;
    	can_handle.Init.NominalTimeSeg1 = 14;
    	can_handle.Init.NominalTimeSeg2 = 2;
        
        // FD only
        can_handle.Init.DataPrescaler = data_prescaler; // 2 for 5Mbit rate with 170 base clock
        can_handle.Init.DataSyncJumpWidth = 1;
        can_handle.Init.DataTimeSeg1 = 14;
        can_handle.Init.DataTimeSeg2 = 2;
        
        // For other bitrates with prescaler changes:
        // 2Mbits is same 14/2 with a prescalar of 5
        // Probably would prefer to change the time quanta instead

    	//can_handle.Init.TimeTriggeredMode = DISABLE;
    	//can_handle.Init.AutoBusOff = ENABLE;
    	//can_handle.Init.AutoWakeUp = DISABLE;
    	//can_handle.Init.ReceiveFifoLocked = DISABLE;
    	//can_handle.Init.TransmitFifoPriority = DISABLE;
        
        can_handle.Init.StdFiltersNbr = 0;
        can_handle.Init.ExtFiltersNbr = 0;
        can_handle.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;

        
        if (HAL_FDCAN_Init(&can_handle) != HAL_OK)
        {
            error_assert(ERR_PERIPHINIT);
            bus_state = CAN_FAULT;
            return 0;
        }

        if (HAL_FDCAN_ConfigGlobalFilter(&can_handle,
                                         FDCAN_ACCEPT_IN_RX_FIFO0,
                                         FDCAN_ACCEPT_IN_RX_FIFO0,
                                         FDCAN_REJECT_REMOTE,
                                         FDCAN_REJECT_REMOTE) != HAL_OK)
        {
            error_assert(ERR_PERIPHINIT);
            bus_state = CAN_FAULT;
            return 0;
        }

        if (HAL_FDCAN_Start(&can_handle) != HAL_OK)
        {
            error_assert(ERR_PERIPHINIT);
            bus_state = CAN_FAULT;
            return 0;
        }

        if (!can_verify_state(HAL_FDCAN_STATE_BUSY,
                              FDCAN_CCCR_MON | FDCAN_CCCR_DAR,
                              FDCAN_CCCR_INIT | FDCAN_CCCR_TEST | FDCAN_CCCR_ASM))
        {
            error_assert(ERR_PERIPHINIT);
            bus_state = CAN_FAULT;
            return 0;
        }

        bus_state = ON_BUS;

        led_blue_on();
    }

    return (bus_state == ON_BUS) ? 1U : 0U;
}


// Disable the CAN peripheral and go off-bus
uint8_t can_disable(void)
{
    if (bus_state == OFF_BUS)
        return 1U;

    if (bus_state == CAN_FAULT)
    {
        if (HAL_FDCAN_Init(&can_handle) != HAL_OK ||
            !can_verify_state(HAL_FDCAN_STATE_READY,
                              FDCAN_CCCR_INIT,
                              FDCAN_CCCR_TEST | FDCAN_CCCR_ASM))
        {
            error_assert(ERR_PERIPHINIT);
            bus_state = CAN_FAULT;
            return 0U;
        }

        bus_state = OFF_BUS;
        led_green_on();
        return 1U;
    }

    if (bus_state != ON_BUS)
        return 0U;

    if (HAL_FDCAN_Stop(&can_handle) != HAL_OK)
    {
        error_assert(ERR_PERIPHINIT);
        bus_state = CAN_FAULT;
        return 0U;
    }

    if (!can_verify_state(HAL_FDCAN_STATE_READY,
                          FDCAN_CCCR_INIT,
                          FDCAN_CCCR_TEST | FDCAN_CCCR_ASM))
    {
        error_assert(ERR_PERIPHINIT);
        bus_state = CAN_FAULT;
        return 0U;
    }

    bus_state = OFF_BUS;
    led_green_on();
    return 1U;
}


uint8_t can_set_data_bitrate(enum can_data_bitrate bitrate)
{
    if (bus_state != OFF_BUS)
        return 0U;

    switch (bitrate)
    {
        case CAN_DATA_BITRATE_2M:
            data_prescaler = 5;
            break;

        case CAN_DATA_BITRATE_5M:
            data_prescaler = 2;
            break;

        default:
            return 0U;
    }

    led_green_on();
    return 1U;
}

// Set the bitrate of the CAN peripheral
uint8_t can_set_bitrate(enum can_bitrate bitrate)
{
    if (bus_state != OFF_BUS)
        return 0U;

    switch (bitrate)
    {
        case CAN_BITRATE_10K:
            prescaler = 1000;
            break;
        case CAN_BITRATE_20K:
            prescaler = 500;
            break;
        case CAN_BITRATE_50K:
            prescaler = 200;
            break;
        case CAN_BITRATE_83_3K:
            prescaler = 120;
            break;
        case CAN_BITRATE_100K:
            prescaler = 100;
            break;
        case CAN_BITRATE_125K:
            prescaler = 80;
            break;
        case CAN_BITRATE_250K:
            prescaler = 40;
            break;
        case CAN_BITRATE_500K:
            prescaler = 20;
            break;
        case CAN_BITRATE_750K:
            prescaler = 7;
            break;
        case CAN_BITRATE_1000K:
            prescaler = 10;
            break;
        default:
            return 0U;
    }

    led_green_on();
    return 1U;
}


// Set CAN peripheral to silent mode
void can_set_silent(uint8_t silent)
{
    (void)silent;
    if (bus_state == OFF_BUS)
        can_handle.Init.Mode = FDCAN_MODE_BUS_MONITORING;
    led_green_on();
}


// Set CAN peripheral to silent mode
void can_set_autoretransmit(uint8_t autoretransmit)
{
    (void)autoretransmit;
    can_autoretransmit = DISABLE;
}



// Receive message from the CAN bus (blocking)
uint32_t can_rx(FDCAN_RxHeaderTypeDef *rx_msg_header, uint8_t* rx_msg_data)
{
    if (bus_state != ON_BUS || rx_msg_header == 0 || rx_msg_data == 0)
        return HAL_ERROR;

    uint32_t status = HAL_FDCAN_GetRxMessage(&can_handle, FDCAN_RX_FIFO0,
                                             rx_msg_header, rx_msg_data);

    if (status == HAL_OK)
        led_blue_on();

    return status;
}


// Check if a CAN message has been received and is waiting in the FIFO
uint8_t is_can_msg_pending(uint8_t fifo)
{
    if (bus_state != ON_BUS || !IS_FDCAN_RX_FIFO(fifo))
    {
        return 0U;
    }

    return (HAL_FDCAN_GetRxFifoFillLevel(&can_handle, fifo) > 0U) ? 1U : 0U;
}
