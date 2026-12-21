//
// Error: handling / reporting of system errors
//

#include "stm32g4xx_hal.h"
#include "error.h"

static uint32_t err_reg = 0;
static uint32_t err_time[ERR_MAX] = {0};
static uint32_t err_last_time = 0;

void error_assert(error_t err)
{
    if (err >= ERR_MAX)
        return;

    uint32_t tick = HAL_GetTick();
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    err_time[err] = tick;
    err_last_time = tick;
    err_reg |= (1UL << err);

    __set_PRIMASK(primask);
}

uint32_t error_timestamp(error_t err)
{
    if (err >= ERR_MAX)
        return 0;

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint32_t timestamp = err_time[err];
    __set_PRIMASK(primask);

    return timestamp;
}

uint32_t error_last_timestamp(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint32_t timestamp = err_last_time;
    __set_PRIMASK(primask);

    return timestamp;
}

uint8_t error_occurred(error_t err)
{
    if (err >= ERR_MAX)
        return 0;

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint8_t occurred = (err_reg & (1UL << err)) != 0U;
    __set_PRIMASK(primask);

    return occurred;
}

uint32_t error_reg(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint32_t value = err_reg;
    __set_PRIMASK(primask);

    return value;
}
