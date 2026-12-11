/** ***********************************************
 * @file cCircularBufferGet.c
 * @brief Implementation of the circular buffer get functionality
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
static inline int32_t popOneItemFromTheBuffer( sCircularBufferControlBlockRaw_t * const handle, void * const copiedData );
static inline int32_t peekOneItemFromTheBuffer( sCircularBufferControlBlockRaw_t * const handle, void * const copiedData );
/******************************** Static Global Variables **********************/
static const uint8_t moduleName[] = "cCircularBufferGet";
#define MODULE_ID 11173

/**************************** HELPER MACROS ************************************/

/****************************** Function implementations ***************/
/**
 * @brief get data from the buffer
 * @param handle Pointer to the circular buffer control block.
 * @param data Pointer to the buffer where the retrieved data will be stored.
 * @note data can only be NULL if zero address is available, meaning
 * you are on an embedded system that addresses ram at zero and you have placed
 * the data there. This is a configuration value.
 * @note Read routine does not need to lock the write mutex ever.
 * @param maxLength Maximum length of the data to be retrieved in elements.
 * @param amountCopied Pointer to a variable that will store the actual amount of data copied in elements.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferPop( sCircularBufferControlBlock_t * const handle, void * const data, size_t const maxLength, size_t * const amountCoppied )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* Make sure everything is good here. */
    size_t currentBufferCount = 0U;
    size_t countTillEnd = 0U;
    int32_t overage = 0;
    size_t actualCount = maxLength;
    size_t copyCount = 0U;
    void * currentIP = data;
    void const * currentReadP = ( ( sCircularBufferControlBlockRaw_t * ) handle )->_pBuffer;
    size_t currentIncomingIndex = 0;
    size_t currentSize = 0;
    size_t i = 0;
    bool mutexAcquired = true;

    if( ( NULL == handle ) || ( NULL == amountCoppied ) )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == ( ( sCircularBufferControlBlockRaw_t * const) handle )->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
    else if( maxLength == 0 )
    {
        retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
    }
    /* Check to see if a null data pointer is allowed */
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FASLE )
    else if( NULL == data )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
#endif
    else
    {
        *amountCoppied = 0;
        /* Start worrying about mutexes. */
        /* Since this operation will use the read index lock the read mutex if 
        present. */
        retValue = READ_MUTEX_AQUIRE;
        if( ( retValue._errorCode == ERROR_NONE ) &&
            ( true == mutexAcquired ) )
        {

            retValue = ACCESS_MUTEX_AQUIRE;
            if( ( retValue._errorCode == ERROR_NONE ) &&
                ( true == mutexAcquired ) )
            {
                /* Get the available data of the buffer */
                currentBufferCount = circularBufferGetSizeInternal( handle );
                /* If the consumer wants more than the buffer can provide */
                if( currentBufferCount < maxLength )
                {
                    actualCount = currentBufferCount;                    
                }
                /* If they only want one */
                if( actualCount <= 1 )
                {
                    (void)popOneItemFromTheBuffer( handle, currentIP );
                }
                else
                {
                    handle->_isFull = false;
                    /* Get How many bytes we have to copy and look for overage */
                    countTillEnd = handle->_bufferSizeInElements -  handle->_tailIndex;
                    copyCount = actualCount * handle->_elementSizeInBytes;
                    overage = actualCount - countTillEnd;
                    if( overage > 0 )
                    {
                        /* If there is a wraparound handle copy to the end of the buffer then set the tail index to zero */
                        copyCount = countTillEnd * handle->_elementSizeInBytes;
                        currentReadP =  &handle->_pBuffer[handle->_tailIndex * handle->_elementSizeInBytes];
                        (void)memcpy( currentIP, currentReadP, copyCount );
                        /* Tail goes to zero */
                        handle->_tailIndex = 0;
                        /* Assign the new data pointer */
                        currentIP = &data[countTillEnd * handle->_elementSizeInBytes];
                        copyCount = ( actualCount - countTillEnd ) * handle->_elementSizeInBytes;
                    }
                    else
                    {
                        overage = 0;
                    }
                    /* Assign the read pointer and copy the remaining data*/
                    currentReadP =  &handle->_pBuffer[handle->_tailIndex * handle->_elementSizeInBytes];
                    (void)memcpy( currentIP, currentReadP, copyCount );
                    handle->_tailIndex += ( actualCount - overage );
                }
                *amountCoppied = actualCount;
            }
            else
            {
                retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX, NULL ) );
            }
        }
        else
        {
            retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_READ_MUTEX, NULL ) );
        }
    }
    return( retValue );
}

/**
 * @brief Peek the buffer for a select number of elements without removing them from the buffer.
 * @param handle Pointer to the circular buffer control block.
 * @param data Pointer to the buffer where the peeked data will be stored.
 * @param maxLength Maximum length of the data to be peeked in elements.
 * @param amountPeeked Pointer to a variable that will store the actual amount of data peek
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferPeek( sCircularBufferControlBlock_t * const handle, void * const data, size_t const maxLength, size_t * const amountPeeked )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* Make sure everything is good here. */
    size_t currentBufferCount = 0U;
    size_t countTillEnd = 0U;
    int32_t actualCount = maxLength;
    size_t copyCount = 0U;
    void * currentIP = data;
    void const * currentReadP = handle->_pBuffer;
    size_t currentIncomingIndex = 0;
    size_t currentSize = 0;
    size_t i = 0;
    bool mutexAcquired = true;

    if( ( NULL == handle ) || ( NULL == amountPeeked ) )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == handle->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
    else if( maxLength == 0 )
    {
        retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
    }
    /* Check to see if a null data pointer is allowed */
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FASLE )
    else if( NULL == data )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
#endif
    else
    {
        *amountPeeked = 0;
        /* Start worrying about mutexes since peek will not modify the buffer in any way we should only worry about
        the access mutex. */
        retValue = ACCESS_MUTEX_AQUIRE;
        if( ( retValue._errorCode == ERROR_NONE ) &&
            ( true == mutexAcquired ) )
        {
            /* Get the available data of the buffer */
            currentBufferCount = circularBufferGetSizeInternal( handle );
            /* If the consumer wants more than the buffer can provide */
            if( currentBufferCount < maxLength )
            {
                actualCount = currentBufferCount;                    
            }
            /* If they only want one */
            if( actualCount <= 1 )
            {
                (void)peekOneItemFromTheBuffer( handle, currentIP );
            }
            else
            {
                /* Get How many bytes we have to copy and look for overage */
                countTillEnd = handle->_bufferSizeInElements -  handle->_tailIndex;
                copyCount = actualCount * handle->_elementSizeInBytes;
                overage = actualCount - countTillEnd;
                /* assign the read pointer */
                currentReadP =  &handle->_pBuffer[handle->_tailIndex * handle->_elementSizeInBytes];
                if( overage > 0 )
                {
                    /* If there is a wraparound handle copy to the end of the buffer then set the tail index to zero */
                    copyCount = countTillEnd * handle->_elementSizeInBytes;                    
                    (void)memcpy( currentIP, currentReadP, copyCount );
                    /* Assign the new data pointer */
                    currentIP = &data[countTillEnd * handle->_elementSizeInBytes];
                    copyCount = ( actualCount - countTillEnd ) * handle->_elementSizeInBytes;
                    /* Move the read pointer to the beginning of the buffer */
                    currentReadP =  handle->_pBuffer;
                }

                /* Copy the data */
                (void)memcpy( currentIP, currentReadP, copyCount );

            }
            *amountCoppied = actualCount;
        }
        else
        {
            retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX, NULL ) );
        }

    }

    return ( retValue );
}

/************************ Static Function Implementations ***************/

/** 
 * @brief Static function that will pop one item from the buffer to the copiedData pointer. It asssumes
 * all mutexes and pointers are already checked, it does no error checking other than ensure
 * that at least one item is on the buffer. will return -1 if there was not an item on the buffer otherwise it 
 * will return the remaining count.
 * @param handle A handle to the circular control block.
 * @param copiedData A pointer to the location where the popped item will be copied.
 * @return The number of items remaining in the buffer, or -1 if the buffer is empty.
 */
static inline int32_t popOneItemFromTheBuffer( sCircularBufferControlBlockRaw_t * const handle, void * const copiedData )
{
    int32_t retValue = circularBufferGetSizeInternal( handle );    
    void * currentP =  &handle->pBuffer[handle->_tailIndex * handle->_elementSizeInBytes];
    if( retValue > 0 )
    {
        (void)memcpy( copiedData, currentP, handle->_elementSizeInBytes );
        retValue = (int32_t)circularBufferIncrementTailInternal( handle );
    }
    else
    {
        retValue = -1;
    }

    return ( retValue );
}

/** 
 * @brief Static function that will peek at one item from the buffer without removing it.
 * @param handle A handle to the circular control block.
 * @param copiedData A pointer to the location where the peeked item will be copied.
 * @return The number of items remaining in the buffer, or -1 if the buffer is empty.
 */
static inline int32_t peekOneItemFromTheBuffer( sCircularBufferControlBlockRaw_t * const handle, void * const copiedData )
{
    int32_t retValue = circularBufferGetSizeInternal( handle );
    void * currentP =  &handle->pBuffer[handle->_tailIndex * handle->_elementSizeInBytes];
    if( retValue > 0 )
    {
        (void)memcpy( copiedData, currentP, handle->_elementSizeInBytes );
    }
    else
    {
        retValue = -1;
    }

    return ( retValue );
}
#ifdef __cplusplus
}  /* extern "C" */
#endif
