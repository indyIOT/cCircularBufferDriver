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
static inline sErrorCompact_t readFromTail( sCircularBufferControlBlockRaw_t const * const handle,
                                            void * const data,
                                            size_t const maxLength,
                                            size_t * const amountRead );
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
sErrorCompact_t circularBufferPop( sCircularBufferControlBlock_t * const bHandle, void * const data, size_t const maxLength, size_t * const amountCoppied )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    sCircularBufferControlBlockRaw_t * const handle = circularBufferGetRawControlBlock( bHandle );
    size_t amountRead = 0U;
    bool mutexAcquired = true;

    if( ( NULL == handle ) || ( NULL == amountCoppied ) )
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
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
    else if( NULL == data )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
#endif
#if ( CIRCULAR_BUFFER_REJECT_ISR_CALLS == DEF_TRUE )
    else if( CIRCULAR_BUFFER_IN_ISR() )
    {
        retValue = CREATE_ERROR( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, NULL );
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
                CIRCULAR_BUFFER_ISR_GUARD_ENTER();
                retValue = readFromTail( handle, data, maxLength, &amountRead );
                /* Only consume what was really read. */
                if( ( retValue._errorCode == ERROR_NONE ) && ( amountRead > 0U ) )
                {
                    handle->_tailIndex = circularBufferAdvanceIndexInternal( handle, handle->_tailIndex, amountRead );
                    handle->_isFull = false;
                    *amountCoppied = amountRead;
                }
                CIRCULAR_BUFFER_ISR_GUARD_EXIT();
                retValue = RETURN_FIRST_ERROR( retValue, ACCESS_MUTEX_UNLOCK );
            }
            else
            {
                retValue =  RETURN_FIRST_ERROR( retValue, 
                                                CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX, NULL ) );
            }
            retValue = RETURN_FIRST_ERROR( retValue, READ_MUTEX_UNLOCK );
        }
        else
        {
            retValue =  RETURN_FIRST_ERROR( retValue, 
                                            CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_READ_MUTEX, NULL ) );
        }
    }
    return( retValue );
}

/**
 * @brief Peek the buffer for a select number of elements without removing them from the buffer.
 * @param bHandle Pointer to the circular buffer control block.
 * @param data Pointer to the buffer where the peeked data will be stored.
 * @param maxLength Maximum length of the data to be peeked in elements.
 * @param amountPeeked Pointer to a variable that will store the actual amount of data peek
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferPeek( sCircularBufferControlBlock_t * const bHandle, void * const data, size_t const maxLength, size_t * const amountPeeked )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    sCircularBufferControlBlockRaw_t * const handle = circularBufferGetRawControlBlock( bHandle );
    size_t amountRead = 0U;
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
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
    else if( NULL == data )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
#endif
#if ( CIRCULAR_BUFFER_REJECT_ISR_CALLS == DEF_TRUE )
    else if( CIRCULAR_BUFFER_IN_ISR() )
    {
        retValue = CREATE_ERROR( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, NULL );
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
            CIRCULAR_BUFFER_ISR_GUARD_ENTER();
            retValue = readFromTail( handle, data, maxLength, &amountRead );
            CIRCULAR_BUFFER_ISR_GUARD_EXIT();
            if( retValue._errorCode == ERROR_NONE )
            {
                *amountPeeked = amountRead;
            }
            retValue = RETURN_FIRST_ERROR( retValue, ACCESS_MUTEX_UNLOCK );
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
 * @brief Static function shared by Pop and Peek: copies up to maxLength elements,
 * oldest first, starting at the tail, through the memory backend. It moves no
 * indices and assumes all mutexes and pointers are already checked.
 * @param handle A handle to the circular control block.
 * @param data Where the elements are copied to.
 * @param maxLength The most elements the caller wants.
 * @param amountRead Set to the number of elements copied, 0 on error or when empty.
 * @return The first error the memory backend reported, if any.
 */
static inline sErrorCompact_t readFromTail( sCircularBufferControlBlockRaw_t const * const handle,
                                            void * const data,
                                            size_t const maxLength,
                                            size_t * const amountRead )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    size_t actualCount = circularBufferGetSizeInternal( handle );
    bool shortRead = false;

    *amountRead = 0U;
    /* If the consumer wants less than the buffer holds only give them that much. */
    if( maxLength < actualCount )
    {
        actualCount = maxLength;
    }

    if( actualCount > 0U )
    {
        retValue = circularBufferReadElementsInternal( handle, handle->_tailIndex, actualCount,
                                                       ( uint8_t * )data, &shortRead );
        if( true == shortRead )
        {
            retValue = CREATE_ERROR( CIRCULAR_BUFFER_MEMORY_SHORT_READ, NULL );
        }
        else if( retValue._errorCode == ERROR_NONE )
        {
            *amountRead = actualCount;
        }
    }

    return ( retValue );
}
#ifdef __cplusplus
}  /* extern "C" */
#endif
