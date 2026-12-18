/** ***********************************************
 * @file cCircularBufferDriverConfig.h
 * @brief Overridable configuration of the circular buffer driver.
 * @author Anthony Garza
 * @copyright All rights reserved 2026
*************************************************/
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "commonMacros.h"
#include "commonTypes.h"
#ifndef C_CIRCULAR_BUFFER_DRIVER_CONFIG_H
#define C_CIRCULAR_BUFFER_DRIVER_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CUSTOM_CIRCULAR_BUFFER_DRIVER_CONFIG

/* No overridable knobs yet -- add them here (guarded by #ifndef, matching
   every other config value in this codebase) as the driver grows. */
#define CIRUCULAR_BUFFER_USE_WRITE_MUTEX                  DEF_TRUE
#define CIRCULAR_BUFFER_USE_READ_MUTEX                    DEF_TRUE
#define CIRCULAR_BUFFER_USE_ACCESS_MUTEX                  DEF_TRUE
#if ( ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE ) || \
      ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE ) || \
      ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE ) )
#define CIRCULAR_BUFFER_USE_MUTEX_DRIVER                  DEF_TRUE
#else
#define CIRCULAR_BUFFER_USE_MUTEX_DRIVER                  DEF_FALSE
#endif

#define CIRCULAR_BUFFER_USE_LOGGING                       DEF_TRUE
/* This will keep the buffer from being initialized with a NULL pointer */
#define CIRCULAR_BUFFER_ALLOW_ADDRESS_0                   DEF_FALSE
/* If both allow malloc and allow memory pools is set to true then memory pools will be used!*/
#define CIRCULAR_BUFFER_ALLOW_MALLOC                      DEF_TRUE
#define CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR        DEF_FALSE


#ifndef CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS
#define CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS                       1000
#endif

/* Whether push/pop/peek/reset may be called from interrupt context (i.e.
 * between IRQ_ENTER() and IRQ_EXIT()).
 *  - DEF_FALSE (default): called from an interrupt they return
 *    CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED and touch nothing. (Detecting
 *    interrupt context needs the IRQ tracker in cMutexDriver, so with every
 *    mutex turned off this check can't be made and isn't.)
 *  - DEF_TRUE: allowed. How the buffer stays consistent depends on the mutex
 *    driver's MUTEX_ALLOW_TRY_LOCK_FROM_ISR:
 *      DEF_TRUE  -> the ISR try-locks each mutex and never blocks. If one is
 *                   held, the call returns CIRCULAR_BUFFER_BUSY (push) or
 *                   CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_xxx_MUTEX (others), and
 *                   the mutex driver re-pends the interrupt once it's freed.
 *      DEF_FALSE -> (or no mutexes at all) the ISR skips the mutexes. To
 *                   keep that safe, every call -- thread or ISR -- does its
 *                   index/data update with interrupts disabled
 *                   (CRITICAL_ENTER()/CRITICAL_EXIT()), so an ISR can never
 *                   land in the middle of a thread's update. Single-core only,
 *                   and interrupts stay off for the length of one memory
 *                   backend read/write/clear. */
#ifndef CIRCULAR_BUFFER_ALLOW_ISR_CALLS
#define CIRCULAR_BUFFER_ALLOW_ISR_CALLS                        DEF_FALSE
#endif

/* Ask the memory backend to read back and verify every write and clear. */
#ifndef CIRCULAR_BUFFER_VERIFY_MEMORY_WRITES
#define CIRCULAR_BUFFER_VERIFY_MEMORY_WRITES              DEF_FALSE
#endif

#ifndef CIRCULAR_BUFFER_ALLIGN_SIZE
#define CIRCULAR_BUFFER_ALLIGN_SIZE                               4
#endif

#endif // CUSTOM_CIRCULAR_BUFFER_DRIVER_CONFIG

/* This was handcounted so do not change unless you change it manually */
#ifndef CIRUCLAR_CONTROL_PRIMATIVE_SIZE
#define CIRUCLAR_CONTROL_PRIMATIVE_SIZE              ( ( 3 * sizeof( bool ) ) + ( sizeof(uint8_t ) ) + \
                                                       ( 3 * sizeof( uint32_t ) ) + ( 3 * sizeof( size_t ) ) + \
                                                       ( 5 * sizeof( void * ) ) ) /* _memory (context + 3 functions) + _pBuffer */
#endif

/* Handcounted size of a single sMutex_t, because this header must never
 * include cMutexDriverPub.h (that's the whole point of keeping the real
 * control block out of cCircularBufferDriverPub.h -- see
 * cCircularBufferDriverControlBlock.h). Measured on a 64-bit Windows build
 * (MUTEX_BACKEND_WIN32: HANDLE nativeHandle + locked + 4 isrWaiters + count).
 * If you change MUTEX_BACKEND, MUTEX_MAX_ISR_WAITERS, or the target's word
 * size, this WILL be wrong -- re-measure sizeof(sMutex_t) and update it;
 * cCircularBufferDriver.c's static assert will fail the build loudly if you
 * forget. */
#ifndef CIRCULAR_BUFFER_MUTEX_SIZE_BYTES
#define CIRCULAR_BUFFER_MUTEX_SIZE_BYTES                            48
#endif

/* Number of the three mutex flags above that are currently enabled -- drives
 * CIRCULAR_BUFFER_CONTROL_BLOCK_SIZE_BYTES below. Recomputed automatically
 * whenever CIRUCULAR_BUFFER_USE_WRITE_MUTEX / CIRCULAR_BUFFER_USE_READ_MUTEX /
 * CIRCULAR_BUFFER_USE_ACCESS_MUTEX change -- no need to hand-maintain a
 * separate size constant per combination. */
#if ( ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE ) && \
      ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE ) && \
      ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE ) )
#define CIRCULAR_BUFFER_ENABLED_MUTEX_COUNT                         3
#elif ( ( ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE ) && ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE ) ) || \
        ( ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE ) && ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE ) ) || \
        ( ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE ) && ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE ) ) )
#define CIRCULAR_BUFFER_ENABLED_MUTEX_COUNT                         2
#elif ( ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE ) || \
        ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE ) || \
        ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE ) )
#define CIRCULAR_BUFFER_ENABLED_MUTEX_COUNT                         1
#else
#define CIRCULAR_BUFFER_ENABLED_MUTEX_COUNT                         0
#endif

/* Size (in bytes) of sCircularBufferControlBlockRaw_t, the real control
 * block defined in cCircularBufferDriverControlBlock.h. Computed from the
 * hand-counted constants above rather than sizeof(sMutex_t)/sizeof(the real
 * struct) directly, so this header (and cCircularBufferDriverPub.h, which
 * uses this to size the opaque sCircularBufferControlBlock_t handle) never
 * has to include cMutexDriverPub.h. Reference points, all hand-measured on
 * the same 64-bit Windows / MUTEX_BACKEND_WIN32 build as
 * CIRCULAR_BUFFER_MUTEX_SIZE_BYTES above (44 + 48 per enabled mutex):
 *   3 mutexes (old default) = 188 bytes
 *   2 mutexes               = 140 bytes
 *   1 mutex (new default)   =  92 bytes
 *   0 mutexes                =  44 bytes
 * cCircularBufferDriver.c has a static assert that fails the build loudly if
 * this and sizeof(sCircularBufferControlBlockRaw_t) ever disagree. */
#ifndef CIRCULAR_BUFFER_CONTROL_BLOCK_SIZE_BYTES
#define CIRCULAR_BUFFER_CONTROL_BLOCK_SIZE_BYTES  \
    ( CIRUCLAR_CONTROL_PRIMATIVE_SIZE + ( CIRCULAR_BUFFER_ENABLED_MUTEX_COUNT * CIRCULAR_BUFFER_MUTEX_SIZE_BYTES ) )
#endif

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* C_CIRCULAR_BUFFER_DRIVER_CONFIG_H */
