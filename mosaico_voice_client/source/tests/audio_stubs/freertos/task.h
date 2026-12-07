#pragma once
void vTaskDelay(unsigned ticks);
typedef void *TaskHandle_t;
int xTaskCreate(void (*fn)(void *), const char *, unsigned, void *, unsigned, TaskHandle_t *);
unsigned ulTaskNotifyTake(int clear, unsigned timeout);
void xTaskNotifyGive(TaskHandle_t);
void vTaskDelete(TaskHandle_t);
