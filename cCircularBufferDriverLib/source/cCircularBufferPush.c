/** ***********************************************
 * @file cCircularBufferPush.c
 * @brief Implementation of the circular buffer push functionality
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
static inline size_t addOneItemToBuffer( sCircularBufferControlBlockRaw_t * const handle, void const * const incomingData );

/******************************** Static Global Variables **********************/
static const uint8_t moduleName[] = "cCircularBufferPush";
#define MODULE_ID 19929


/**************************** HELPER MACROS ************************************/

/****************************** Function implementations ***************/
/**
 * @brief add data to the buffer
 * @param handle Pointer to the circular buffer control block.
 * @note This adds elements to the buffer, and if they are overwriting old it is
 * entirely possible. For example if you add 20 items to a ten item buffer
 * then you will only have the last ten items. And the buffer will be full.
 * @note incoming data can only be NULL if zero address is available, meaning
 * you are on an embedded system that addresses ram at zero and you have placed
 * the data there. This is a configuration value. 
 * @param incomingData Pointer to the data to be added.
 * @param Count Count of the data to be added in elements.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferPush( sCircularBufferControlBlock_t * const handle, 
                                    void const * const incomingData, 
                                    size_t const count )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* Make sure everything is good here. */
    size_t currentBufferCount = 0U;
    size_t countTillEnd = 0U;
    int32_t overage = 0;
    int32_t actualCount = count;
    size_t copyCount = count * handle->_elementSizeInBytes;
    void const * currentIP = incomingData;
    void * currentWriteP = handle->_pBuffer;
    size_t currentIncomingIndex = 0;
    size_t currentWriteIndex = handle->_headIndex * handle->_elementSizeInBytes;    
    bool mutexAcquired = true; /* Default to true so that if mutexes are disabled it believes the mutex is acquired */
    bool readAccessLocked = false;

    if(  NULL == handle )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == handle->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
    else if( count == 0 )
    {
        retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
    }
    /* Do the Mutex dance */
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FASLE )
    else if( NULL == incomingData )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
#endif
    else
    {
        /** A Push is by default a write operation so lock the WRITE */
        retValue = WRITE_MUTEX_AQUIRE;
        if( ( retValue._errorCode == ERROR_NONE ) &&
            ( true == mutexAcquired ) )
        {
            /* Need to make sure we can just plop it on or if we need
            to do some wrapping. Also count on whether or not 
            we will need to move the tail. */
            currentBufferCount = circularBufferGetSizeInternal( handle );
            overage = count - (int32_t)( handle->_bufferSizeInElements - currentBufferCount );
            // On a push only need to lock the read Mutex if the buffer is full
            // or if the buffer will be full after the push. 
            if( overage >= 0 )
            {
                retValue = READ_MUTEX_AQUIRE;
                readAccessLocked = true;
            }

            if( ( retValue._errorCode == ERROR_NONE ) &&
                ( true == mutexAcquired ) )
            {         
                retValue = ACCESS_MUTEX_AQUIRE;
                if( ( retValue._errorCode == ERROR_NONE ) &&
                    ( true == mutexAcquired ) )
                {
                    if( count == 1U )
                    {
                        currentBufferCount = addOneItemToBuffer( handle,  incomingData );
                    }
                    else
                    {
                        /* If we are writing more elements than the buffer can hold
                         Just reset the buffer and write them to the beginning setting
                         isFull to true */
                        if( handle->_bufferSizeInElements < count )
                        {
                            copyCount = handle->_bufferSizeInBytes;
                            currentIncomingIndex = ( count * handle->__elementSizeInBytes ) - handle->_bufferSizeInBytes;
                            currentIP = &incomingData[ currentIncomingIndex ];
                            handle->_headIndex = 0;
                            handle->_tailIndex = 0;
                            handle->_isFull = true;
                            (void)memcpy( currentWriteP, currentIP, copyCount); 
                        }
                        else
                        {
                            /* Need to make sure we can just plop it on or if we need
                            to do some wrapping. Also count on whether or not 
                            we will need to move the tail. */
                            countTillEnd = handle->_bufferSizeInElements -  handle->_headIndex;
                            currentWriteP = &handle->_pBuffer[currentWriteIndex];
                            /* Wrap required?*/
                            if( countTillEnd < count )
                            {                                
                                copyCount = countTillEnd * handle->_elementSizeInBytes;
                                (void)memcpy( currentWriteP, currentIP, copyCount );                                
                                handle->_headIndex = 0;
                                currentWriteIndex = 0;
                                actualCount = count - countTillEnd;                                
                                currentWriteP = handle->_pBuffer;
                                currentIP = &incomingData[]
                                copyCount = actualCount * handle->_elementSizeInBytes;
                            }
                            /* Copy the remaining data */
                            (void)memcpy( currentWriteP, currentIP, copyCount);
                            /* Tail Movement requried */
                            if( overage > 0 )
                            { 
                                handle->_tailIndex = handle->_headIndex;
                                handle->_isFull = true;
                            }
                        }
                   }
                    retValue = ACCESS_MUTEX_UNLOCK;
                }
                else
                {
                    retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX, NULL ) );
                }

                /* Only free the read access if we locked it.*/
                if( readAccessLocked == true )
                {
                    retValue = RETURN_FIRST_ERROR( retValue, READ_MUTEX_UNLOCK );
                }
            }
            else
            {
                retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_READ_MUTEX, NULL ) );
            }

            retValue =  RETURN_FIRST_ERROR( retValue, WRITE_MUTEX_UNLOCK );
        }
        else
        {
            retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_WRITE_MUTEX, NULL ) );
        }
  
    }
    retrun( retValue );
}

/************************ Static Function Implementations ***************/
/**
 * @brief Static function that will add one item to the buffer. IT assumes that
 * all mutexes are handled externally. And does no error checking.
 * @param handle A handle to the circular control block.
 * @param incomingData One item to be added to the buffer.
 * @return current size of the buffer.
 */
static inline size_t addOneItemToBuffer( sCircularBufferControlBlock_t * const handle, void  const * const incomingData )
{
    size_t retValue = 0u;
    void * currentP =  &handle->pBuffer[handle->_headIndex * handle->_elementSizeInBytes];
    (void)memcpy( currentP, incomingData, handle->_elementSizeInBytes);
    retValue = circularBufferIncrementHeadInternal( handle );
    return ( retValue );
}


#ifdef __cplusplus
}  /* extern "C" */
#endif
