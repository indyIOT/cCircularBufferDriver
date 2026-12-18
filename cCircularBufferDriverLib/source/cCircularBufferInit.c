/** ***********************************************
 * @file cCircularBufferInit.c
 * @brief Implementation of the circular buffer driver
 * @author Anthony Garza
 * @copyright All rights reserved 2026
*************************************************/
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "commonMacros.h"
#include "commonTypes.h"
#include "cCircularBufferDriverConfig.h"
#include "cCircularBufferDriverPub.h"
#include "cCircularBufferDriverVersion.h"
#include "cCircularBufferDriver.h"
#ifdef __cplusplus
extern "C" {
#endif
/******************************** Type definitions ****************************/

/********************************Static functions Prototypes *************/
static inline sErrorCompact_t circularBufferInitAssignBuffer( sCircularBufferControlBlockRaw_t * const handle,
                                                                void * const buffer,
                                                                size_t const bufferSizeInElements,
                                                                size_t const elementSizeInBytes );
/******************************** Static Global Variables **********************/
static const uint8_t moduleName[] = "cCircularBufferInit";
#define MODULE_ID 10654

/**************************** HELPER MACROS ************************************/

/****************************** Function implementations ***************/
/**
 * @brief initialize the ciruclar buffer with a given buffer and size.
 * @note You must call this function before using the circular buffer.
 * @note For a RAM buffer you must provide buffer unless CIRCULAR_BUFFER_ALLOW_ADDRESS_0
 * is set to DEF_TRUE in cCircularBufferDriverConfig.h, or allow Malloc is set to DEF_TRUE,
 * in which case the buffer will be allocated for you.
 * @param handle Pointer to the circular buffer control block.
 * @param buffer Pointer to the RAM buffer to be used for the circular buffer. Must be
 * NULL when memory is not NULL.
 * @param bufferSizeInElements Size of the buffer in elements.
 * @param elementSizeInBytes Size of each element in the buffer in bytes.
 * @param memory NULL for a RAM buffer, otherwise the external memory backend
 * (context + read / write / clear, all required) the buffer lives in. Copied.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferInit( sCircularBufferControlBlock_t * const bHandle,
                                    void * const buffer,
                                    size_t const bufferSizeInElements,
                                    size_t const elementSizeInBytes,
                                    sMemoryInterface_t const * const memory )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    sCircularBufferControlBlockRaw_t * const handle = circularBufferGetRawControlBlock( bHandle );
    if( bHandle == NULL )
    {
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else if( handle->_isInitialized == true )
    {
        retValue = CREATE_ERROR( ERROR_ALREADY_INITIALIZED, NULL );
    }
    else if( bufferSizeInElements == 0 || elementSizeInBytes == 0 )
    {
        retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
    }
    else if( ( memory != NULL ) &&
             ( ( memory->read == NULL ) || ( memory->write == NULL ) || ( memory->clear == NULL ) ) )
    {
        /* An external backend has no sensible default: the RAM fallbacks would
           treat the device's context as RAM. */
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else if( ( memory != NULL ) && ( buffer != NULL ) )
    {
        /* Storage is either a RAM buffer or a backend, never both. */
        retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
    }
    else
    {
        if( memory == NULL )
        {
            /* Assign (or allocate) the RAM buffer and route it through the RAM backend. */
            retValue = circularBufferInitAssignBuffer( handle, buffer, bufferSizeInElements, elementSizeInBytes );
            handle->_memory.context = handle->_pBuffer;
            handle->_memory.read = circularBufferReadMemoryFallback;
            handle->_memory.write = circularBufferWriteMemoryFallback;
            handle->_memory.clear = circularBufferMemoryClearFallback;
        }
        else
        {
            handle->_pBuffer = NULL;
#if ( ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) || ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE ) )
            handle->_isBufferAllocated = false;
#endif
            handle->_memory = *memory;
        }
        /* only continue if no previous error has occurred */
        if( retValue._errorCode == ERROR_NONE )
        {
            handle->_bufferSizeInBytes = ( bufferSizeInElements * elementSizeInBytes );
            handle->_elementSizeInBytes = elementSizeInBytes;
            handle->_bufferSizeInElements = bufferSizeInElements;
            handle->_emptyByteContent = 0U;
            handle->_headIndex = 0U;
            handle->_tailIndex = 0U;
            handle->_isFull = false;
            handle->_isInitialized = true;
#if ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE )
            retValue = mutexInit( &handle->_writeMutex );
#endif
#if ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE )
            retValue =  RETURN_FIRST_ERROR( retValue, mutexInit( &handle->_readMutex ) );
#endif
#if ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE )
            retValue =  RETURN_FIRST_ERROR( retValue, mutexInit( &handle->_accessMutex ) );
#endif
            if( retValue._errorCode == ERROR_NONE )
            {
                /* Reset the buffer to clear it and set head == tail */
                retValue = circularBufferReset( bHandle );
            }

            if( retValue._errorCode != ERROR_NONE )
            {
                /* If the mutexes or the first clear failed, free the buffer if it was allocated */
#if ( ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) || ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE ) )
                if( handle->_isBufferAllocated )
                {
#if ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE )
                    free( handle->_pBuffer );
                    handle->_pBuffer = NULL;
                    handle->_memory.context = NULL;
#endif
                    handle->_isBufferAllocated = false;
                }
#endif
                handle->_isInitialized = false;
            }
        }
    }

    return ( retValue );
}

/************************ Static Function Implementations ***************/
/**
 * @brief Static function that will initialize the circular buffer with a given buffer and size.
 * @note This is called by init and not intended to be called by the user.
 * @param handle Pointer to the circular buffer control block.
 * @param buffer Pointer to the buffer to be used for the circular buffer.
 * @param bufferSizeInElements Size of the buffer in elements.
 * @param elementSizeInBytes Size of each element in the buffer in bytes.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
static inline sErrorCompact_t circularBufferInitAssignBuffer( sCircularBufferControlBlockRaw_t * const handle,
                                                                void * const buffer,
                                                                size_t const bufferSizeInElements,
                                                                size_t const elementSizeInBytes )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
#if ( ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) || ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE ) )
    handle->_isBufferAllocated = false;
#endif
    /* Initialize the buffer based on the provided parameters */
    /* If the buffer is NULL, and we can use alloc then alloc it. */
    if( buffer == NULL )
    {
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_TRUE )
        handle->_pBuffer = buffer;
#elif ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE )
        #error "Not yet implemented: CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR is set to DEF_TRUE, but memory pool allocation is not yet implemented."
        handle->_isBufferAllocated = true;
#elif ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE )
        handle->_pBuffer = malloc( bufferSizeInElements * elementSizeInBytes );
        if( handle->_pBuffer == NULL )
        {
            retValue = CREATE_ERROR( ERROR_OUT_OF_MEMORY, NULL );
        }
        else
        {
            handle->_isBufferAllocated = true;
        }
#else
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
#endif
    }
    else
    {
        handle->_pBuffer = buffer;
    }

    return ( retValue );
}

#ifdef __cplusplus
}  /* extern "C" */
#endif
