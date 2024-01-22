#ifndef _EXT_INTERRUPTS_H_
#define _EXT_INTERRUPTS_H_

#include <stdint.h>

/// @addtogroup External interrupts control module
/// @{
#define EXTI_PREEMPT_PRIO 5
#define EXTI_SUB_PRIO     0

/// @brief Initializes EXTI lines. 
/// @param  No
void ext_interrupts_init(void);

/// @brief Sets callback function to the line. It will be called only
/// @brief if the line was configured properly in the @ref(ext_interrupts_init())
/// @param line 
/// @param cb 
/// @return 
int ext_interrupts_set_cb(uint32_t line, void (*cb)(void));
void ext_interrupts_enable(uint32_t line);
void ext_interrupts_disable(uint32_t line);
void ext_interrupts_clear_pending(uint32_t line);
/// @}

#endif