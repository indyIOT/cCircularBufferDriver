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

extern sCircularBufferDriverControlStruct_t * const THIS;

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

#if ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE )
#define READ_MUTEX_AQUIRE           MUTEX_IF_IRQ_TRY( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_readMutex, CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS, &mutexAcquired )
#define READ_MUTEX_UNLOCK           mutexUnlock( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_readMutex )
#else
#define READ_MUTEX_ACQUIRE          CREATE_ERROR( ERROR_NONE, NULL )
#define READ_MUTEX_UNLOCK           CREATE_ERROR( ERROR_NONE, NULL )
#endif

#if ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE )
#define WRITE_MUTEX_AQUIRE           MUTEX_IF_IRQ_TRY( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_writeMutex, CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS, &mutexAcquired )
#define WRITE_MUTEX_UNLOCK           mutexUnlock( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_writeMutex )
#else
#define WRITE_MUTEX_AQUIRE          CREATE_ERROR( ERROR_NONE, NULL )
#define WRITE_MUTEX_UNLOCK          CREATE_ERROR( ERROR_NONE, NULL )
#endif

#if ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE )
#define ACCESS_MUTEX_AQUIRE           MUTEX_IF_IRQ_TRY( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_accessMutex, CIRCULAR_BUFFER_MUTEX_TIMEOUT_MS, &mutexAcquired )
#define ACCESS_MUTEX_UNLOCK           mutexUnlock( &( ( sCircularBufferControlBlockRaw_t * ) handle )->_accessMutex )
#else
#define ACCESS_MUTEX_AQUIRE          CREATE_ERROR( ERROR_NONE, NULL )
#define ACCESS_MUTEX_UNLOCK          CREATE_ERROR( ERROR_NONE, NULL )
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
    handle->_isFull = fullAtIncrement;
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

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* C_CIRCULAR_BUFFER_DRIVER_H */
