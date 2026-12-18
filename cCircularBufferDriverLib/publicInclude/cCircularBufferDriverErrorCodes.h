/** ***********************************************
 * @file cCircularBufferDriverErrorCodes.h
 * @brief Error codes specific to the circular buffer driver, past the common
 *        error codes shared by every module (see commonTypes.h's eCommonErrorCodes_t).
 * @author Anthony Garza
 * @copyright All rights reserved 2026
*************************************************/
#include <stdint.h>
#include "commonTypes.h"
#include "cCircularBufferDriverConfig.h"
#ifndef C_CIRCULAR_BUFFER_DRIVER_ERROR_CODES_H
#define C_CIRCULAR_BUFFER_DRIVER_ERROR_CODES_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CIRCULAR_BUFFER_DRIVER_ERROR_CODES
#define CIRCULAR_BUFFER_DRIVER_ERROR_CODES
/**
 * @brief Circular buffer driver error codes. Starts at END_OF_COMMON_ERRORS
 *        so these never collide with the common error codes every module
 *        shares. Add real codes here as they're needed (e.g. buffer full,
 *        buffer empty, element size mismatch).
 */
typedef enum
{
    CIRCULAR_BUFFER_FIRST_ERROR_UNUSED            = END_OF_COMMON_ERRORS,
    CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_WRITE_MUTEX,
    CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_READ_MUTEX,
    CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX,
    /** The memory backend's read reported success but returned fewer bytes than requested. */
    CIRCULAR_BUFFER_MEMORY_SHORT_READ,
    /** A push from an interrupt couldn't get one of its mutexes because it
        was held. Nothing was written; the interrupt is re-pended by the
        mutex driver once the mutex frees up, so it can simply retry then. */
    CIRCULAR_BUFFER_BUSY,
    /** Push/pop/peek/reset was called from an interrupt while
        CIRCULAR_BUFFER_ALLOW_ISR_CALLS is DEF_FALSE. Nothing was touched. */
    CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED,
    LAST_CIRCULAR_BUFFER_DRIVER_ERROR_CODE = CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED
} eCircularBufferDriverErrorCodes_t;
#endif // CIRCULAR_BUFFER_DRIVER_ERROR_CODES

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* C_CIRCULAR_BUFFER_DRIVER_ERROR_CODES_H */
