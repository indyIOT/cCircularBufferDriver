/*********************************************************************
 * @file cCircularBufferDriver.h
 * @brief Private interface for the circular buffer driver.
 * @author Anthony Garza
 * @copyright All rights reserved 2026
 *********************************************************************/
#include <stdint.h>
#include <stdbool.h>
#include "commonMacros.h"
#include "commonTypes.h"
#include "cCircularBufferDriverConfig.h"
#include "cCircularBufferDriverErrorCodes.h"
#include "cCircularBufferDriverPub.h"
#include "cCircularBufferDriverControlBlock.h"

#ifndef C_CIRCULAR_BUFFER_DRIVER_H
#define C_CIRCULAR_BUFFER_DRIVER_H
#ifdef __cplusplus
extern "C" {
#endif

/*************************************** Type Definitions used by driver */
typedef struct
{
    sCommonDriverControlStruct_t _driverControl; /* Control structure for the circular buffer driver */
    logCallback_t logMessageFunction; /* Pointer to a function for logging information */
    createErrorCallback_t createErrorFunction; /* Pointer to a function for creating errors */
} sCircularBufferDriverControlStruct_t;



/*********************  ***External Circular Buffer Driver Private Interface ********/

/* THIS is file-static in cCircularBufferDriver.c so it cannot collide with other drivers' THIS (e.g. cMutexDriver). */

/**************************** HELPER MACROS ************************************/
#ifndef ERROR_NONE
#define ERROR_NONE 0U
#endif

#ifndef NO_ERROR
#define NO_ERROR 0U
#endif

#define ACCESSOR_MUTEX_LOCKED                                               0x01
#define READ_MUTEX_LOCKED                                                   0x02
#define WRITE_MUTEX_LOCKED                                                  0x04
#ifndef CREATE_ERROR
#define CREATE_ERROR( errorCode, errorMessage ) \
    createCircularBufferDriverErrorSafe( errorCode, MODULE_ID, __LINE__, errorMessage, moduleName )
#endif

/*************************** Interrupt-context handling ************************
 * See CIRCULAR_BUFFER_ALLOW_ISR_CALLS in cCircularBufferDriverConfig.h. Three
 * modes fall out of it and the mutex driver's MUTEX_ALLOW_TRY_LOCK_FROM_ISR:
 *  1. ISR calls not allowed -> CIRCULAR_BUFFER_REJECT_ISR_CALLS: each public
 *     op returns CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED when called from one.
 *  2. Allowed, mutex driver allows ISR try-lock -> ISR try-locks the mutexes.
 *  3. Allowed, but no ISR try-lock (or no mutexes) ->
 *     CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES: the ISR skips the mutexes and every
 *     caller wraps its index/data update in CIRCULAR_BUFFER_ISR_GUARD_xxx().
 ******************************************************************************/
#if !defined( CIRCULAR_BUFFER_ALLOW_ISR_CALLS ) || \
    ( ( CIRCULAR_BUFFER_ALLOW_ISR_CALLS != DEF_TRUE ) && ( CIRCULAR_BUFFER_ALLOW_ISR_CALLS != DEF_FALSE ) )
#error "CIRCULAR_BUFFER_ALLOW_ISR_CALLS must be defined as DEF_TRUE or DEF_FALSE (see cCircularBufferDriverConfig.h)"
#endif

/* irqNestingDepth() lives in cMutexDriver, so this is only usable when the
   mutex driver is linked in. */
#define CIRCULAR_BUFFER_IN_ISR()                ( irqNestingDepth() > 0U )

#if ( CIRCULAR_BUFFER_ALLOW_ISR_CALLS == DEF_TRUE )
    #define CIRCULAR_BUFFER_REJECT_ISR_CALLS        DEF_FALSE
    #if ( ( CIRCULAR_BUFFER_USE_MUTEX_DRIVER == DEF_TRUE ) && ( MUTEX_ALLOW_TRY_LOCK_FROM_ISR == DEF_TRUE ) )
        #define CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES   DEF_FALSE
    #else
        #define CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES   DEF_TRUE
    #endif
#else
    #define CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES       DEF_FALSE
    /* Without the mutex driver there's no IRQ tracker to ask, so no check. */
    #define CIRCULAR_BUFFER_REJECT_ISR_CALLS        CIRCULAR_BUFFER_USE_MUTEX_DRIVER
#endif

#if ( CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES == DEF_TRUE )
/* Mode 3: an ISR doesn't take the mutexes (it can't wait, and isn't allowed
   to try), so it can't tell whether it interrupted a thread mid-update.
   Making every update run with interrupts off means it never can have. */
#define CIRCULAR_BUFFER_ISR_GUARD_ENTER()       CRITICAL_ENTER()
#define CIRCULAR_BUFFER_ISR_GUARD_EXIT()        CRITICAL_EXIT()
#define CIRCULAR_BUFFER_MUTEX_ACQUIRE( M )      ( CIRCULAR_BUFFER_IN_ISR() ? (sErrorCompact_t)BLANK_ERROR_STRUCT : mutexLock( ( M ), CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS ) )
#define CIRCULAR_BUFFER_MUTEX_RELEASE( M )      ( CIRCULAR_BUFFER_IN_ISR() ? (sErrorCompact_t)BLANK_ERROR_STRUCT : mutexUnlock( ( M ) ) )
#else
/* Modes 1 and 2: from a thread, block for up to the timeout. From an ISR
   (mode 2 only -- mode 1 rejected the call already), try once and report
   the result in the caller's local 'mutexAcquired'. */
#define CIRCULAR_BUFFER_ISR_GUARD_ENTER()       ( (void)0 )
#define CIRCULAR_BUFFER_ISR_GUARD_EXIT()        ( (void)0 )
#define CIRCULAR_BUFFER_MUTEX_ACQUIRE( M )      MUTEX_IF_IRQ_TRY( ( M ), CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS, &mutexAcquired )
#define CIRCULAR_BUFFER_MUTEX_RELEASE( M )      mutexUnlock( ( M ) )
#endif

#if ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE )
#define READ_MUTEX_AQUIRE           CIRCULAR_BUFFER_MUTEX_ACQUIRE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_readMutex )
#define READ_MUTEX_UNLOCK           CIRCULAR_BUFFER_MUTEX_RELEASE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_readMutex )
#else
#define READ_MUTEX_AQUIRE           (sErrorCompact_t)BLANK_ERROR_STRUCT
#define READ_MUTEX_UNLOCK           (sErrorCompact_t)BLANK_ERROR_STRUCT
#endif

#if ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE )
#define WRITE_MUTEX_AQUIRE           CIRCULAR_BUFFER_MUTEX_ACQUIRE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_writeMutex )
#define WRITE_MUTEX_UNLOCK           CIRCULAR_BUFFER_MUTEX_RELEASE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_writeMutex )
#else
#define WRITE_MUTEX_AQUIRE          (sErrorCompact_t)BLANK_ERROR_STRUCT
#define WRITE_MUTEX_UNLOCK          (sErrorCompact_t)BLANK_ERROR_STRUCT
#endif

#if ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE )
#define ACCESS_MUTEX_AQUIRE           CIRCULAR_BUFFER_MUTEX_ACQUIRE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_accessMutex )
#define ACCESS_MUTEX_UNLOCK           CIRCULAR_BUFFER_MUTEX_RELEASE( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_accessMutex )
#else
#define ACCESS_MUTEX_AQUIRE          (sErrorCompact_t)BLANK_ERROR_STRUCT
#define ACCESS_MUTEX_UNLOCK          (sErrorCompact_t)BLANK_ERROR_STRUCT
#endif

/*************************Function Prototypes  ***********************************************/
/**
 * @brief Creates an sErrorCompact_t, going through the registered create-error
 *        callback if the driver has been initialized, or filling the struct
 *        directly if it has not.
 * @note This exists so CREATE_ERROR is safe to use even when the driver was
 *       never initialized -- calling straight through THIS->createErrorFunction
 *       in that state would dereference a null function pointer, since nothing
 *       has set it yet. Mirrors createMutexDriverErrorSafe() in cMutexDriver /
 *       createIntegrityDriverErrorSafe() in cIntegrityDriver.
 * @param errorCode The error code for this error.
 * @param fileModuleEnum The module ID where the error occurred.
 * @param lineNumber The source line where the error occurred.
 * @param errorMessage A message describing the error.
 * @param callerModuleName The name of the module reporting the error.
 * @return sErrorCompact_t structure containing the error information.
 */
extern sErrorCompact_t createCircularBufferDriverErrorSafe( uint16_t errorCode,
                                                             uint16_t fileModuleEnum,
                                                             uint16_t lineNumber,
                                                             uint8_t const * const errorMessage,
                                                             uint8_t const * const callerModuleName );

/**
 * @brief Default RAM memory backend, used when circularBufferInit() is handed a
 *        NULL memory interface. context is the base pointer of the RAM region
 *        and offset a byte offset into it, so these work for any pointer width.
 */
extern sErrorCompact_t circularBufferReadMemoryFallback( void * const context,
                                                         memOffset_t const offset,
                                                         uint8_t * const buffer,
                                                         size_t const length,
                                                         size_t * const amountRead );

extern sErrorCompact_t circularBufferWriteMemoryFallback( void * const context,
                                                          memOffset_t const offset,
                                                          uint8_t const * const buffer,
                                                          size_t const lengthSizeBytes,
                                                          bool const verifyWrite );

extern sErrorCompact_t circularBufferMemoryClearFallback( void * const context,
                                                          memOffset_t const offset,
                                                          uint8_t const emptyByteContents,
                                                          size_t const lengthSizeBytes,
                                                          bool const verifyClear );

#if ( defined( CIRCULAR_BUFFER_VERIFY_MEMORY_WRITES ) && ( CIRCULAR_BUFFER_VERIFY_MEMORY_WRITES == DEF_TRUE ) )
#define CIRCULAR_BUFFER_VERIFY_WRITES       true
#else
#define CIRCULAR_BUFFER_VERIFY_WRITES       false
#endif

/***********************************STATIC INLINE FUNCTIONS *********************************/
static inline size_t circularBufferGetSizeInternal( sCircularBufferControlBlockRaw_t const * const handle );
static inline size_t circularBufferIncrementHeadInternal( sCircularBufferControlBlockRaw_t * const handle );
static inline size_t circularBufferIncrementTailInternal( sCircularBufferControlBlockRaw_t * const handle );
/**
 * @brief Static function that will check the current size of the buffer, it will
 * only do zero errorchecking to do so expects handle to be initialized and not equal
 * to NULL.
 * @param handle to a circular buffer control block
 * @return The curent Count of items in the circular buffer.
 */
static inline size_t circularBufferGetSizeInternal( sCircularBufferControlBlockRaw_t const * const handle )
{    
    size_t retValue = handle->_bufferSizeInElements;
    if( false == handle->_isFull )
    {
        if( handle->_headIndex == handle->_tailIndex )
        {
            retValue = 0;
        }
        else
        {
            retValue = handle->_headIndex;
            if( handle->_headIndex < handle->_tailIndex )
            {
                retValue += handle->_bufferSizeInElements;
            }
            retValue -= handle->_tailIndex;
        }
    }

    return ( retValue );
}

/**
 * @brief Static function that will increment the head index, it will do this with
 * wrap around and set isfull if neccissary. It will not check for initialized
 * or NULL.
 * @note I realize mod can be used but mod usess alot of instructions where as
 * just coding it out uses a lot less. 
 * @param handle to a circular buffer control block
 * @return The curent Count of items in the circular buffer.
 */
static inline size_t circularBufferIncrementHeadInternal( sCircularBufferControlBlockRaw_t * const handle )
{
    size_t currentSize = circularBufferGetSizeInternal( handle );
    bool fullAtIncrement = handle->_isFull;
    if( fullAtIncrement == true )
    {
        currentSize = circularBufferIncrementTailInternal( handle );
    }

    /* Increment the head. */
    handle->_headIndex++;
    if( handle->_headIndex >= handle->_bufferSizeInElements )
    {
        handle->_headIndex = 0;
    }
    /* Full if it already was (the tail moved with us) or the head just caught the tail. */
    handle->_isFull = ( fullAtIncrement || ( handle->_headIndex == handle->_tailIndex ) );
    currentSize++;

    return ( currentSize );
}

/**
 * @brief Static function that will increment the tail index, it will do this with
 * wrap around and clear isfull if neccissary. It will not check for initialized
 * or NULL.
 * @note I realize mod can be used but mod usess alot of instructions where as
 * just coding it out uses a lot less. 
 * @param handle to a circular buffer control block
 * @return The curent Count of items in the circular buffer.
 */
static inline size_t circularBufferIncrementTailInternal( sCircularBufferControlBlockRaw_t * const handle )
{
    size_t currentSize = circularBufferGetSizeInternal( handle );
    bool fullAtIncrement = handle->_isFull;
    /* Only decrement buffer if there is anything in there. */
    if( 0 < currentSize )
    {
        handle->_isFull = false;
        handle->_tailIndex++;
        if ( handle->_tailIndex >= handle->_bufferSizeInElements )
        {
            handle->_tailIndex = 0;
        }
        currentSize--;
    }

    return ( currentSize );
}

/**
 * @brief Moves an element index forward by count, wrapping at the end of the buffer.
 * @note count must not exceed _bufferSizeInElements.
 * @param handle to a circular buffer control block
 * @param index The index to move.
 * @param count How many elements to move it.
 * @return The new index.
 */
static inline uint32_t circularBufferAdvanceIndexInternal( sCircularBufferControlBlockRaw_t const * const handle,
                                                           uint32_t const index,
                                                           size_t const count )
{
    size_t newIndex = (size_t)index + count;
    if( newIndex >= handle->_bufferSizeInElements )
    {
        newIndex -= handle->_bufferSizeInElements;
    }
    return ( (uint32_t)newIndex );
}

/**
 * @brief Reads count elements starting at element startIndex into dest through
 *        the memory backend, splitting into two reads when the range wraps past
 *        the end of the buffer. Touches no indices.
 * @note Does no argument checking; count must not exceed _bufferSizeInElements.
 * @param handle to a circular buffer control block
 * @param startIndex First element to read.
 * @param count Number of elements to read.
 * @param dest Where to put them, count * _elementSizeInBytes bytes.
 * @param shortRead Set true if the backend reported success but returned fewer
 *        bytes than requested; the caller turns that into an error.
 * @return The first error the backend reported, if any.
 */
static inline sErrorCompact_t circularBufferReadElementsInternal( sCircularBufferControlBlockRaw_t const * const handle,
                                                                  uint32_t const startIndex,
                                                                  size_t const count,
                                                                  uint8_t * const dest,
                                                                  bool * const shortRead )
{
    size_t const countTillEnd = handle->_bufferSizeInElements - startIndex;
    size_t const firstCount = ( count > countTillEnd ) ? countTillEnd : count;
    size_t const firstBytes = firstCount * handle->_elementSizeInBytes;
    size_t const secondBytes = ( count - firstCount ) * handle->_elementSizeInBytes;
    size_t amountRead = 0U;
    /* Initialized from the call (not BLANK_ERROR_STRUCT) so this header also compiles as C++14. */
    sErrorCompact_t retValue = handle->_memory.read( handle->_memory.context,
                                                     (memOffset_t)startIndex * (memOffset_t)handle->_elementSizeInBytes,
                                                     dest, firstBytes, &amountRead );

    *shortRead = false;
    if( ( retValue._errorCode == ERROR_NONE ) && ( amountRead != firstBytes ) )
    {
        *shortRead = true;
    }
    /* Wrapped: the rest comes from the start of the buffer. */
    if( ( retValue._errorCode == ERROR_NONE ) && ( false == *shortRead ) && ( secondBytes > 0U ) )
    {
        amountRead = 0U;
        retValue = handle->_memory.read( handle->_memory.context, 0U, &dest[firstBytes], secondBytes, &amountRead );
        if( ( retValue._errorCode == ERROR_NONE ) && ( amountRead != secondBytes ) )
        {
            *shortRead = true;
        }
    }

    return ( retValue );
}

/**
 * @brief Writes count elements from src starting at element startIndex through
 *        the memory backend, splitting into two writes when the range wraps
 *        past the end of the buffer. Touches no indices.
 * @note Does no argument checking; count must not exceed _bufferSizeInElements.
 * @param handle to a circular buffer control block
 * @param startIndex First element to write.
 * @param count Number of elements to write.
 * @param src The data, count * _elementSizeInBytes bytes.
 * @return The first error the backend reported, if any.
 */
static inline sErrorCompact_t circularBufferWriteElementsInternal( sCircularBufferControlBlockRaw_t const * const handle,
                                                                   uint32_t const startIndex,
                                                                   size_t const count,
                                                                   uint8_t const * const src )
{
    size_t const countTillEnd = handle->_bufferSizeInElements - startIndex;
    size_t const firstCount = ( count > countTillEnd ) ? countTillEnd : count;
    size_t const firstBytes = firstCount * handle->_elementSizeInBytes;
    size_t const secondBytes = ( count - firstCount ) * handle->_elementSizeInBytes;
    /* Initialized from the call (not BLANK_ERROR_STRUCT) so this header also compiles as C++14. */
    sErrorCompact_t retValue = handle->_memory.write( handle->_memory.context,
                                                      (memOffset_t)startIndex * (memOffset_t)handle->_elementSizeInBytes,
                                                      src, firstBytes, CIRCULAR_BUFFER_VERIFY_WRITES );
    /* Wrapped: the rest goes to the start of the buffer. */
    if( ( retValue._errorCode == ERROR_NONE ) && ( secondBytes > 0U ) )
    {
        retValue = handle->_memory.write( handle->_memory.context, 0U, &src[firstBytes], secondBytes,
                                          CIRCULAR_BUFFER_VERIFY_WRITES );
    }

    return ( retValue );
}

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* C_CIRCULAR_BUFFER_DRIVER_H */
