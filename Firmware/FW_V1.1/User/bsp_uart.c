#include "bsp_uart.h"

/* ============================================================
 * 1. 全局句柄注册（供 HAL 回调使用）
 * ============================================================ */
#define MAX_UART_HANDLES  4
static UART_Handle_t *g_handles[MAX_UART_HANDLES] = {NULL};

static void _RegisterHandle(UART_Handle_t *p)
{
    for (int i = 0; i < MAX_UART_HANDLES; i++) {
        if (g_handles[i] == NULL) { g_handles[i] = p; break; }
    }
}

static UART_Handle_t *_FindHandle(UART_HandleTypeDef *huart)
{
    for (int i = 0; i < MAX_UART_HANDLES; i++) {
        if (g_handles[i] != NULL && g_handles[i]->huart == huart) return g_handles[i];
    }
    return NULL;
}

/* ============================================================
 * 2. 初始化
 * ============================================================ */
void UART_Init(UART_Handle_t *p, void *huart, UART_TxMode_t tx_mode, UART_RxMode_t rx_mode)
{
    memset(p, 0, sizeof(UART_Handle_t));
    p->huart = huart;
    p->tx_mode = tx_mode;
    p->rx_mode = rx_mode;
    _RegisterHandle(p);

    UART_HandleTypeDef *h = (UART_HandleTypeDef *)huart;

    /* 根据接收模式启动不同的硬件接收 */
    switch (rx_mode) {
        case UART_RX_IT:
            HAL_UART_Receive_IT(h, p->rx_fifo, 1);
            break;

        case UART_RX_IDLE:
            __HAL_UART_ENABLE_IT(h, UART_IT_IDLE);
            HAL_UART_Receive_IT(h, p->rx_fifo, 1);
            break;

        case UART_RX_DMA:
            HAL_UART_Receive_DMA(h, p->dma_buffer, UART_DMA_BUFFER_SIZE);
            break;

        case UART_RX_DMA_IDLE:
            __HAL_UART_ENABLE_IT(h, UART_IT_IDLE);
            HAL_UART_Receive_DMA(h, p->dma_buffer, UART_DMA_BUFFER_SIZE);
            break;

        default: break;
    }
}

void UART_RegisterByteCallback(UART_Handle_t *p, void (*callback)(void *huart, uint8_t byte))
{
    if (p) p->on_rx_byte = callback; 
}

void UART_RegisterIdleCallback(UART_Handle_t *p, void (*callback)(void*, uint8_t*, uint16_t))
{
    if (p) p->on_idle_frame = callback;
}

void UART_RegisterDMACompleteCallback(UART_Handle_t *p, UART_DMACallback_t callback)
{
    if (p) p->on_dma_complete = callback;
}

/* ============================================================
 * 3. 发送
 * ============================================================ */
bool UART_Send(UART_Handle_t *p, const uint8_t *data, uint16_t len, uint32_t timeout)
{
    UART_HandleTypeDef *h = (UART_HandleTypeDef *)p->huart;
    switch (p->tx_mode) {
        case UART_TX_BLOCKING: return HAL_UART_Transmit(h, (uint8_t*)data, len, timeout) == HAL_OK;
        case UART_TX_IT:       return HAL_UART_Transmit_IT(h, (uint8_t*)data, len) == HAL_OK;
        case UART_TX_DMA:      return HAL_UART_Transmit_DMA(h, (uint8_t*)data, len) == HAL_OK;
        default: return false;
    }
}

/* ============================================================
 * 4. 接收（统一接口）
 * ============================================================ */
uint16_t UART_Receive(UART_Handle_t *p, uint8_t *buf, uint16_t size, uint32_t timeout)
{
    UART_HandleTypeDef *h = (UART_HandleTypeDef *)p->huart;
    uint32_t start = HAL_GetTick();

    switch (p->rx_mode) {
        case UART_RX_BLOCKING:
            return HAL_UART_Receive(h, buf, size, timeout) == HAL_OK ? size : 0;

        case UART_RX_IT:
        case UART_RX_IDLE: {
            uint16_t cnt = 0;
            while (cnt < size) {
                if (p->rx_head != p->rx_tail) {
                    buf[cnt++] = p->rx_fifo[p->rx_tail];
                    p->rx_tail = (p->rx_tail + 1) % UART_RX_FIFO_SIZE;
                    start = HAL_GetTick();
                } else if (HAL_GetTick() - start >= timeout) {
                    break;
                }
                HAL_Delay(1);
            }
            return cnt;
        }

        case UART_RX_DMA:
        case UART_RX_DMA_IDLE: {
            /* 读取 DMA 循环缓冲区中的新数据 */
            uint16_t current = UART_DMA_BUFFER_SIZE - __HAL_DMA_GET_COUNTER(h->hdmarx);
            uint16_t cnt = 0;
            while (cnt < size && p->dma_last_index != current) {
                buf[cnt++] = p->dma_buffer[p->dma_last_index];
                p->dma_last_index = (p->dma_last_index + 1) % UART_DMA_BUFFER_SIZE;
                start = HAL_GetTick();
            }
            if (cnt == 0 && (HAL_GetTick() - start >= timeout)) return 0;
            return cnt;
        }

        default: return 0;
    }
}

/* ============================================================
 * 5. 空闲帧接口
 * ============================================================ */
bool UART_IsFrameReady(UART_Handle_t *p)
{
    return p ? p->idle_frame_ready : false;
}

void UART_GetFrame(UART_Handle_t *p, const uint8_t **ppData, uint16_t *pLen)
{
    if (p && ppData && pLen) {
        *ppData = p->idle_frame;
        *pLen = p->idle_frame_len;
        p->idle_frame_ready = false;  /* 自动清除标志 */
    }
}

/* ============================================================
 * 6. HAL 回调
 * ============================================================ */

/* 单字节接收完成回调（用于 IT / DMA / DMA_IDLE 模式） */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    UART_Handle_t *p = _FindHandle(huart);
    if (!p) return;

    if (p->rx_mode == UART_RX_IT || p->rx_mode == UART_RX_IDLE) {
        uint8_t byte = p->rx_fifo[0];
        if (p->on_rx_byte) p->on_rx_byte(huart, byte);

        /* 存入 FIFO（溢出时丢弃） */
        uint16_t next = (p->rx_head + 1) % UART_RX_FIFO_SIZE;
        if (next != p->rx_tail) {
            p->rx_fifo[p->rx_head] = byte;
            p->rx_head = next;
        } else {
            p->rx_overflow = true;
        }
        /* 重新启动接收 */
        HAL_UART_Receive_IT(huart, p->rx_fifo, 1);
    }

    if (p->rx_mode == UART_RX_DMA || p->rx_mode == UART_RX_DMA_IDLE) {
        if (p->on_dma_complete != NULL) {
            p->on_dma_complete(huart, p->dma_buffer, UART_DMA_BUFFER_SIZE);
        }
    }

}

/* 空闲中断回调（用于 IDLE/DMA_IDLE 模式） */
void HAL_UART_IRQHandler_IDLE(UART_HandleTypeDef *huart)
{
    UART_Handle_t *p = _FindHandle(huart);
    if (!p) return;

    uint32_t isrflags = READ_REG(huart->Instance->SR);
    uint32_t cr1its = READ_REG(huart->Instance->CR1);

    /* 空闲中断检测 */
    if ((isrflags & USART_SR_IDLE) && (cr1its & USART_CR1_IDLEIE)) {
        __HAL_UART_CLEAR_IDLEFLAG(huart);

        if (p->rx_mode == UART_RX_IDLE) {
            /* IT 模式下的空闲中断：FIFO 中的所有数据作为一帧 */
            uint16_t len = (p->rx_head >= p->rx_tail) ? (p->rx_head - p->rx_tail) 
                                                      : (UART_RX_FIFO_SIZE - p->rx_tail + p->rx_head);
            if (len > 0) {
                /* 从 FIFO 拷贝到帧缓存 */
                for (uint16_t i = 0; i < len; i++) {
                    p->idle_frame[i] = p->rx_fifo[(p->rx_tail + i) % UART_RX_FIFO_SIZE];
                }
                p->idle_frame_len = len;
                p->idle_frame_ready = true;
                p->rx_tail = p->rx_head;  /* 清空 FIFO */

                if (p->on_idle_frame) {
                    p->on_idle_frame(huart, p->idle_frame, len);
                }
            }
        }
        else if (p->rx_mode == UART_RX_DMA_IDLE) {
            /* DMA 模式下的空闲中断：DMA 缓冲区中的数据作为一帧 */
            uint16_t current = UART_DMA_BUFFER_SIZE - __HAL_DMA_GET_COUNTER(huart->hdmarx);
            uint16_t len;
            if (current >= p->dma_last_index) {
                len = current - p->dma_last_index;
            } else {
                len = UART_DMA_BUFFER_SIZE - p->dma_last_index + current;
            }

            if (len > 0) {
                /* 拷贝到帧缓存 */
                for (uint16_t i = 0; i < len; i++) {
                    uint16_t idx = (p->dma_last_index + i) % UART_DMA_BUFFER_SIZE;
                    p->idle_frame[i] = p->dma_buffer[idx];
                }
                p->idle_frame_len = len;
                p->idle_frame_ready = true;
                p->dma_last_index = current;

                if (p->on_idle_frame) {
                    p->on_idle_frame(huart, p->idle_frame, len);
                }
            }
        }
    }
}

/* ============================================================
 * 7. printf重定向
 * ============================================================ */

/**
  * @brief  重定向 printf 的输出到串口
  * @param  ch 要发送的字符
  * @param  f  文件指针（标准库要求的参数，一般不使用）
  * @retval 返回发送的字符
  */
int fputc(int ch, FILE *f)
{
         HAL_UART_Transmit(&UART_HANDLE, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
         return ch;
}
