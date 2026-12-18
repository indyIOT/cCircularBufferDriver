/** ***********************************************
 * @file cCircularBufferReset.c
 * @brief Implementation of the circular buffer reset functionality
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
static const uint8_t moduleName[] = "cCircularBufferReset";
#define MODULE_ID 22274


/**************************** HELPER MACROS ************************************/

/****************************** Function implementations ***************/
/**
 * @brief Reset the cirucular buffer clear it and head == tail.
 * @param handle Pointer to the circular buffer control block.
 * @return sErrorCompact_t structure containing error information if an 
 *  error occurred.
 */
sErrorCompact_t circularBufferReset( sCircularBufferControlBlock_t * const bHandle )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    sCircularBufferControlBlockRaw_t * const handle = circularBufferGetRawControlBlock( bHandle );
    bool mutexAcquired = true;

    // Do some checks then reset the buffer.
    if( NULL == handle  )
    {
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else if( false == handle->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
#if ( CIRCULAR_BUFFER_REJECT_ISR_CALLS == DEF_TRUE )
    else if( CIRCULAR_BUFFER_IN_ISR() )
    {
        retValue = CREATE_ERROR( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, NULL );
    }
#endif
    else
    {
        retValue = WRITE_MUTEX_AQUIRE;
        if( ( retValue._errorCode == ERROR_NONE ) &&
            ( true == mutexAcquired ) )
        {
            retValue = READ_MUTEX_AQUIRE;
            if( ( retValue._errorCode == ERROR_NONE ) &&
                ( true == mutexAcquired ) )
            {
                retValue = ACCESS_MUTEX_AQUIRE;
                if( ( retValue._errorCode == ERROR_NONE ) &&
                    ( true == mutexAcquired ) )
                {
                    CIRCULAR_BUFFER_ISR_GUARD_ENTER();
                    retValue = handle->_memory.clear( handle->_memory.context,
                                                      0U,
                                                      (uint8_t)handle->_emptyByteContent,
                                                      handle->_bufferSizeInBytes,
                                                      CIRCULAR_BUFFER_VERIFY_WRITES );
                    /* Indices are reset even if the clear failed: the contents are
                       no longer trusted, so the buffer is empty either way. */
                    handle->_headIndex = 0;
                    handle->_tailIndex = 0;
                    handle->_isFull = false;
                    CIRCULAR_BUFFER_ISR_GUARD_EXIT();
                    retValue = RETURN_FIRST_ERROR( retValue, ACCESS_MUTEX_UNLOCK );
                }
                else
                {
                    retValue =  RETURN_FIRST_ERROR( retValue, CREATE_ERROR( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX, NULL ) );
                }

                retValue = RETURN_FIRST_ERROR( retValue, READ_MUTEX_UNLOCK );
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

    return ( retValue );
}


#ifdef __cplusplus
}  /* extern "C" */
#endif
