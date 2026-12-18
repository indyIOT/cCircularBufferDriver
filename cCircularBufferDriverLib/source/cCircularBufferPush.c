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
sErrorCompact_t circularBufferPush( sCircularBufferControlBlock_t * const bHandle,
                                    void const * const incomingData,
                                    size_t const count )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* Make sure everything is good here. */
    size_t currentBufferCount = 0U;
    size_t freeCount = 0U;
    size_t writeCount = count;
    uint32_t startIndex = 0U;
    bool willBeFull = false;
    sCircularBufferControlBlockRaw_t * const handle = circularBufferGetRawControlBlock( bHandle );
    uint8_t const * currentIP = ( uint8_t const * )incomingData;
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
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
    else if( NULL == incomingData )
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
        /* Do the Mutex dance */
        /** A Push is by default a write operation so lock the WRITE */
        retValue = WRITE_MUTEX_AQUIRE;
        if( ( retValue._errorCode == ERROR_NONE ) &&
            ( true == mutexAcquired ) )
        {
            /* Will this push fill the buffer (and so possibly move the tail)? */
            currentBufferCount = circularBufferGetSizeInternal( handle );
            freeCount = handle->_bufferSizeInElements - currentBufferCount;
            willBeFull = ( count >= freeCount );
            // On a push only need to lock the read Mutex if the buffer is full
            // or if the buffer will be full after the push.
            if( true == willBeFull )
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
                    CIRCULAR_BUFFER_ISR_GUARD_ENTER();
                    /* Work out willBeFull again now that nothing else can move the
                       indices: the first answer was taken before the read/access
                       mutexes were held, so a pop (or, when ISRs skip the mutexes,
                       an ISR push or pop) may have changed the size since. */
                    currentBufferCount = circularBufferGetSizeInternal( handle );
                    freeCount = handle->_bufferSizeInElements - currentBufferCount;
                    willBeFull = ( count >= freeCount );

                    /* If we are writing more elements than the buffer can hold only the
                       last bufferSize elements survive: write those from the start. */
                    startIndex = handle->_headIndex;
                    if( handle->_bufferSizeInElements < count )
                    {
                        currentIP = &currentIP[ ( count - handle->_bufferSizeInElements ) * handle->_elementSizeInBytes ];
                        writeCount = handle->_bufferSizeInElements;
                        startIndex = 0U;
                    }

                    /* Write through the memory backend, wrapping if needed. Indices only
                       move once the data is really stored. */
                    retValue = circularBufferWriteElementsInternal( handle, startIndex, writeCount, currentIP );
                    if( retValue._errorCode == ERROR_NONE )
                    {
                        handle->_headIndex = circularBufferAdvanceIndexInternal( handle, startIndex, writeCount );
                        /* Tail movement required. If the buffer is exactly filled head lands on
                           tail, so isFull must be set or the size reads as 0. */
                        if( true == willBeFull )
                        {
                            handle->_tailIndex = handle->_headIndex;
                            handle->_isFull = true;
                        }
                    }
                    CIRCULAR_BUFFER_ISR_GUARD_EXIT();
                    retValue = RETURN_FIRST_ERROR( retValue, ACCESS_MUTEX_UNLOCK );
                }
                else
                {
                    /* From an ISR the try-lock found it held (no error, just not
                       acquired): report busy. From a thread the mutex driver's
                       timeout error is already in retValue and wins. */
                    retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_BUSY, NULL ) );
                }

                /* Only free the read access if we locked it.*/
                if( readAccessLocked == true )
                {
                    retValue = RETURN_FIRST_ERROR( retValue, READ_MUTEX_UNLOCK );
                }
            }
            else
            {
                retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_BUSY, NULL ) );
            }

            retValue =  RETURN_FIRST_ERROR( retValue, WRITE_MUTEX_UNLOCK );
        }
        else
        {
            retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_BUSY, NULL ) );
        }
    }
    return( retValue );
}

#ifdef __cplusplus
}  /* extern "C" */
#endif
