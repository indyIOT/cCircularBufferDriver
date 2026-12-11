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
static inline sErrorCompact_t circularBufferInitAssignBuffer( sCircularBufferControlBlock_t * const handle, 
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
 * @note You must provide a buffer for this function unless CIRCULAR_BUFFER_ALLOW_ADDRESS_0 
 * is set to DEF_TRUE in cCircularBufferDriverConfig.h. Or if allow Malloc is set to DEF_TRUE 
 * in cCircularBufferDriverConfig.h, then the buffer will be allocated for you.
 * @param handle Pointer to the circular buffer control block.
 * @param buffer Pointer to the buffer to be used for the circular buffer.
 * @param bufferSizeInElements Size of the buffer in elements.
 * @param elementSizeInBytes Size of each element in the buffer in bytes.
 * @param writeMem this is a write memory function pointer it is okay to pass a NULL
 * to this, if a NULL is passed then the driver will just use normal memcpy. This,
 * allows a driover to use flash memory.
 * @param readMem this is a read memory function pointer it is okay to pass a NULL to it
 * if a null is passed the the driver will just use normal memcpys.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferInit( sCircularBufferControlBlock_t * const handle, 
                                    void * const buffer, 
                                    size_t const bufferSizeInElements, 
                                    size_t const elementSizeInBytes,
                                    writeMemoryFunctionPtr_t writeMem,
                                    readMemoryFunctionPtr_t readMem,
                                    memClearFunctionPtr_t memClear )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    if( handle == NULL )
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
    else
    {
        /* Assign the buffer to the control block */
        retValue = circularBufferInitAssignBuffer( handle, buffer, bufferSizeInElements, elementSizeInBytes );
        /* only continue if no previous error has occurred */
        if( retValue._errorCode == ERROR_NONE )
        {
            handle->_bufferSizeInBytes = ( bufferSizeInElements * elementSizeInBytes );
            handle->_elementSizeInBytes = elementSizeInBytes;
            handle->_bufferSizeInElements = bufferSizeInElements;
            /* Default to static versions */
            handle->writeMem = (writeMemoryFunctionPtr_t)writeMemoryFallback;
            handle->readMem = (readMemoryFunctionPtr_t)readMemoryFallback;
            handle->memClear = (memClearFunctionPtr_t)memoryClearFallback;

            /** If passed in non NULL ones then do USE those. */
            if( writeMem != NULL )
            {
                handle->writeMem = writeMem,
            }

            if( readMem != NULL )
            {
                handle->readMem = readMem,
            }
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
            if( retValue._errorCode != ERROR_NONE )
            {
                /* If any of the mutex initializations failed, free the buffer if it was allocated */
                if( handle->_isBufferAllocated )
                {
#if ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE )
                    free( handle->_pBuffer );
                    handle->_pBuffer = NULL;
#endif
                    handle->_isBufferAllocated = false;
                }
                handle->_isInitialized = false;
            }
            else
            {
                /* Reset the buffer to clear it and set head == tail */
                retValue = circularBufferReset( handle );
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
static inline sErrorCompact_t circularBufferInitAssignBuffer( sCircularBufferControlBlock_t * const handle, 
                                                                void * const buffer, 
                                                                size_t const bufferSizeInElements, 
                                                                size_t const elementSizeInBytes )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* Initialize the buffer based on the provided parameters */
    /* If the buffer is NULL, and we can use alloc then alloc it. */
    if( buffer == NULL )
    {
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_TRUE )
        handle->_pBuffer = buffer;
elif ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE )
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
