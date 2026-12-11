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
sErrorCompact_t circularBufferReset( sCircularBufferControlBlock_t * const handle )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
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
                    retValue = handle->memClear( handle->_pBuffer, handle->_bufferSizeInBytes, )
                    (void)memset( handle->_pBuffer, 0, handle->_bufferSizeInBytes );
                    handle->_headIndex = 0;
                    handle->_tailIndex = 0;
                    handle->_isFull = false;                    
                    retValue = ACCESS_MUTEX_UNLOCK;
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
