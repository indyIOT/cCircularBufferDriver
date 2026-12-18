/** ***********************************************
 * @file cCircularBufferDriver.c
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

/* sCircularBufferControlBlock_t (the opaque handle every circularBufferXxx()
 * takes -- see cCircularBufferDriverPub.h) is just a byte array sized to
 * match sCircularBufferControlBlockRaw_t (the real struct, see
 * cCircularBufferDriverControlBlock.h). These fail the build loudly the
 * moment the two drift apart -- see CIRCULAR_BUFFER_CONTROL_BLOCK_SIZE_BYTES
 * in cCircularBufferDriverConfig.h for what to do when they fire. */
AG_STATIC_ASSERT( sizeof( sCircularBufferControlBlock_t ) == sizeof( sCircularBufferControlBlockRaw_t ),
                  "sCircularBufferControlBlock_t (opaque) and sCircularBufferControlBlockRaw_t (real) have drifted apart in size -- update CIRCULAR_BUFFER_CONTROL_BLOCK_SIZE_BYTES" );
AG_STATIC_ASSERT( AG_ALIGNOF( sCircularBufferControlBlock_t ) == AG_ALIGNOF( sCircularBufferControlBlockRaw_t ),
                  "sCircularBufferControlBlock_t (opaque) and sCircularBufferControlBlockRaw_t (real) have drifted apart in alignment" );

/********************************Static functions Prototypes *************/
static uint16_t getModuleId( void );
static uint8_t const * getModuleVersionString( void );
static sCommonVersionStruct_t getModuleVersion( void );
static uint8_t const * getModuleName( void );
static bool isDriverInitialized( void );
/******************************** Static Global Variables **********************/
static const uint8_t moduleName[] = "cCircularBufferDriver";
#define MODULE_ID 56145

static sCircularBufferDriverControlStruct_t circularBufferDriverControlStruct = {
    ._driverControl = {
        ._driverInfo = {
                        ._moduleName = moduleName,
                        ._moduleVersionString = CIRCULAR_BUFFER_DRIVER_VERSION_STRING,
                        ._moduleID = MODULE_ID,
                        ._moduleVersion = { ._major = CIRCULAR_BUFFER_DRIVER_VERSION_MAJOR,
                                            ._minor = CIRCULAR_BUFFER_DRIVER_VERSION_MINOR,
                                            ._patch = CIRCULAR_BUFFER_DRIVER_VERSION_PATCH,
                                            ._buildType = CIRCULAR_BUFFER_DRIVER_VERSION_BUILD_TYPE_ENUM
                        },
                        ._isInitialized = false
        },
        ._driverAccessors = {
                            .getModuleIdFunction = getModuleId,
                            .getModuleVersionStringFunction = getModuleVersionString,
                            .getModuleNameFunction = getModuleName,
                            .getModuleVersionFunction = getModuleVersion,
                            .isDriverInitializedFunction = isDriverInitialized },
    },
    .logMessageFunction = NULL,
    .createErrorFunction = NULL
};

/************************************Driver wide variables ********************/
static sCircularBufferDriverControlStruct_t * const THIS = &circularBufferDriverControlStruct;

/** Error codes and their messages */
#if ( ( LOG_FULL_ERROR_MESSAGE == DEF_TRUE ) || ( ERROR_MESSAGE_FULL == DEF_TRUE ) )
#define  CIRCULAR_BUFFER_ERROR_COUNT  ( LAST_CIRCULAR_BUFFER_DRIVER_ERROR_CODE - END_OF_COMMON_ERRORS + 1U )
static sErrorCodeMessagePair_t ciruclarBufferErrorPairs[] =
{
    { ( CIRCULAR_BUFFER_FIRST_ERROR_UNUSED - END_OF_COMMON_ERRORS ), "Unable to acquire the WRITE MUTEX" },
    { ( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_WRITE_MUTEX - END_OF_COMMON_ERRORS ), "Unable to acquire the WRITE MUTEX" },
    { ( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_READ_MUTEX - END_OF_COMMON_ERRORS ), "Unable to acquire the READ MUTEX" },
    { ( CIRCULAR_BUFFER_UNABLE_TO_ACQUIRE_ACCESSOR_MUTEX - END_OF_COMMON_ERRORS ), "Unable to acquire the ACCESSOR MUTEX" },
    { ( CIRCULAR_BUFFER_MEMORY_SHORT_READ - END_OF_COMMON_ERRORS ), "Memory backend returned fewer bytes than requested" },
    { ( CIRCULAR_BUFFER_BUSY - END_OF_COMMON_ERRORS ), "Circular buffer busy -- a mutex was held when called from an interrupt" },
    { ( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED - END_OF_COMMON_ERRORS ), "Circular buffer called from an interrupt but CIRCULAR_BUFFER_ALLOW_ISR_CALLS is off" },
    { CIRCULAR_BUFFER_ERROR_COUNT, "BUFFER ERRROR OUT OF RANGE" },
};
#endif 
/**************************** HELPER MACROS ************************************/

/****************************** Function implementations ***************/

/**
 * @brief Creates an sErrorCompact_t, going through the registered create-error
 *        callback if the driver has been initialized, or filling the struct
 *        directly if it has not.
 * @note This exists so CREATE_ERROR is safe to use even when the driver was
 *       never initialized -- calling straight through THIS->createErrorFunction
 *       in that state would dereference a null function pointer, since nothing
 *       has set it yet.
 * @param errorCode Errorcode to create the structure with.
 * @param fileModuleEnum this is a hash of the file name.
 * @param lineNumber Line number where the error is created.
 * @param errorMessage A Null terminated c string of the error message.
 * @param callerModuleName Name of the module calling the error. 
 * @return sErrorCompact_t structure containing the error information.
 */
sErrorCompact_t createCircularBufferDriverErrorSafe( uint16_t errorCode,
                                                     uint16_t fileModuleEnum,
                                                     uint16_t lineNumber,
                                                     uint8_t const * const errorMessage,
                                                     uint8_t const * const callerModuleName )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    uint8_t const * errorMessageToUse = NULL;
    if( THIS->createErrorFunction != NULL )
    {
        if( errorMessage != NULL )
        {
#if ( ( LOG_FULL_ERROR_MESSAGE == DEF_TRUE ) || ( ERROR_MESSAGE_FULL == DEF_TRUE ) )
            errorMessageToUse = &errorMessage[0];
#endif
        }        
#if ( ( LOG_FULL_ERROR_MESSAGE == DEF_TRUE ) || ( ERROR_MESSAGE_FULL == DEF_TRUE ) )
        else
        {
            if( errorCode >= END_OF_COMMON_ERRORS )
            {
                uint16_t errorIndex = errorCode - END_OF_COMMON_ERRORS;
                if( errorIndex < CIRCULAR_BUFFER_ERROR_COUNT )
                {
                    errorMessageToUse = (uint8_t const *)ciruclarBufferErrorPairs[ errorIndex ]._errorMessage;
                }
                else
                {
                    errorMessageToUse = (uint8_t const *)ciruclarBufferErrorPairs[ CIRCULAR_BUFFER_ERROR_COUNT ]._errorMessage;
                }
            }
        }
#endif
        retValue = THIS->createErrorFunction( errorCode, fileModuleEnum, lineNumber, false, errorMessageToUse, callerModuleName );
    }
    else
    {
        /* Driver isn't initialized (or createErrorFunction was never set), so
           there is no registered callback to call through -- fill the struct
           directly instead of dereferencing a null function pointer. */
        retValue._errorCode = errorCode;
        retValue._fileModuleEnum = fileModuleEnum;
        retValue._lineNumber = lineNumber;
        retValue._flags = 0;
    }

    return ( retValue );
}

/**
 * @brief Reinterprets an opaque control block handle as a pointer to the
 *        real sCircularBufferControlBlockRaw_t. See cCircularBufferDriverPub.h.
 * @param handle Pointer to the opaque control block to reinterpret.
 * @return Pointer to the real sCircularBufferControlBlockRaw_t structure.
 */
sCircularBufferControlBlockRaw_t * circularBufferGetRawControlBlock( sCircularBufferControlBlock_t * const handle )
{
    return ( ( handle == NULL ) ? NULL : (sCircularBufferControlBlockRaw_t *)( (void *)handle ) );
}

/**
 * @brief Const-qualified counterpart to circularBufferGetRawControlBlock().
 *        See cCircularBufferDriverPub.h.
 * @param handle Pointer to the opaque control block to reinterpret.
 * @return Pointer to the real sCircularBufferControlBlockRaw_t structure.
 */
sCircularBufferControlBlockRaw_t const * circularBufferGetRawControlBlockConst( sCircularBufferControlBlock_t const * const handle )
{
    return ( ( handle == NULL ) ? NULL : (sCircularBufferControlBlockRaw_t const *)( (void const *)handle ) );
}

/**
 * @brief Function to initialize the circular buffer driver. This should be
 *        called before any other functions are used.
 * @param createErrorCallback Pointer to a function for creating errors for the circular buffer driver.
 * @param logCallback Pointer to a function for logging messages for the circular buffer driver.
 * @return sErrorCompact_t structure containing the error information if an error occurred.
 */
sErrorCompact_t initCircularBufferDriver( createErrorCallback_t createErrorCallback,
                                          logCallback_t logCallback )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    if( THIS->_driverControl._driverInfo._isInitialized == false )
    {
        if( createErrorCallback == NULL )
        {
            retValue = CREATE_ERROR( ERROR_NULL_POINTER,
                                     NULL );
            if( logCallback != NULL )
            {
                (void)logCallback( THIS->_driverControl._driverInfo._moduleID,
                                   __LINE__,
                                   LOGGING_TYPE_CRITICAL,
                                   "Circular Buffer Driver Initialization Failed: Create Error Callback function pointer is NULL." );
            }
        }
        else if( logCallback == NULL )
        {
            retValue = CREATE_ERROR( ERROR_NULL_POINTER,
                                     NULL );
        }
        else
        {
            THIS->createErrorFunction = createErrorCallback;
            THIS->logMessageFunction = logCallback;
            THIS->_driverControl._driverInfo._isInitialized = true;
        }
    }
    else
    {
        retValue = CREATE_ERROR( ERROR_ALREADY_INITIALIZED, NULL );
    }

    return ( retValue );
}

#ifdef UNIT_TESTS
/**
 * @brief Test-only hook that resets the circular buffer driver back to an uninitialized state.
 * @note Compiled only when UNIT_TESTS is defined. See cCircularBufferDriverPub.h.
 */
void resetCircularBufferDriverForTest( void )
{
    THIS->_driverControl._driverInfo._isInitialized = false;
    THIS->logMessageFunction = NULL;
    THIS->createErrorFunction = NULL;
}
#endif

/**
 * @brief Function to get the circular buffer driver information.
 */
sCommonDriverAccessorStruct_t const * const getCircularBufferDriverInfoAccessors( void )
{
    return (sCommonDriverAccessorStruct_t const * const)( &THIS->_driverControl._driverAccessors );
}

/**
 * @brief Check if the buffer is empty
 * @param handle Pointer to the circular buffer control block.
 * @param isEmpty Pointer to a variable that will store the result.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferIsEmpty( sCircularBufferControlBlock_t * const handle, bool * const isEmpty )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    /* handle is the opaque sCircularBufferControlBlock_t -- reinterpret it as
     * the real struct once, up front, then work against raw from here down.
     * This is the pattern every other circularBufferXxx() function below
     * still needs to adopt (they currently dereference handle->_xxx directly,
     * which no longer compiles now that sCircularBufferControlBlock_t is just
     * a byte array -- see cCircularBufferDriverPub.h / cCircularBufferDriverControlBlock.h). */
    sCircularBufferControlBlockRaw_t * const raw = circularBufferGetRawControlBlock( handle );

    // Do some checks then pass back whether or not the buffer is full.
    if( ( NULL == raw ) || ( NULL == isEmpty ) )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == raw->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
    else
    {
        *isEmpty = false;

        if( false == raw->_isFull )
        {
            *isEmpty = ( raw->_headIndex == raw->_tailIndex );
        }
    }

    return ( retValue );
}

/**
 * @brief Check if the buffer is full
 * @param handle Pointer to the circular buffer control block.
 * @param isFull Pointer to a variable that will store the result.
 * @return sErrorCompact_t structure containing error information if an error occurred.
 */
sErrorCompact_t circularBufferIsFull( sCircularBufferControlBlock_t * const handle, 
                                      bool * const isFull )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    // Do some checks then pass back whether or not the buffer is full.
    if( ( NULL == handle ) || ( NULL == isFull ) )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == ( ( sCircularBufferControlBlockRaw_t * const )handle )->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED , NULL );
    }
    else
    {
        *isFull =  ( ( sCircularBufferControlBlockRaw_t * const )handle )->_isFull;
    }

    return ( retValue );
}


/** 
 * @brief accessor to get the current number of available elements.
 * @param handle Pointer to the circular buffer control block.
 * @param currentCount Pointer to a variable that will store the current number of available elements.
 * @return sErrorCompact_t structure containing error information if an error occurred.
*/
sErrorCompact_t circularBufferGetSize( sCircularBufferControlBlock_t const * const handle, size_t * const currentCount )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    // Do some checks Null pointer, init size
    if( ( NULL == handle ) || ( NULL == currentCount ) )
    {
        retValue = CREATE_ERROR(ERROR_NULL_POINTER, NULL );
    }
    else if( false == ( ( sCircularBufferControlBlockRaw_t * const )handle )->_isInitialized )
    {
        retValue = CREATE_ERROR( ERROR_UNINITIALIZED, NULL );
    }
    else
    {
        *currentCount = circularBufferGetSizeInternal( ( sCircularBufferControlBlockRaw_t const * const )handle );
    }

    return ( retValue );
}

/* RAM backend helpers: with CIRCULAR_BUFFER_ALLOW_ADDRESS_0 a NULL context is a
   real RAM address (0), so it is only rejected when that is not allowed. */
#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_TRUE )
#define FALLBACK_CONTEXT_INVALID( context )     ( false )
#else
#define FALLBACK_CONTEXT_INVALID( context )     ( NULL == ( context ) )
#endif

/**
 * @brief Default RAM read: copies length bytes from context + offset into buffer.
 */
sErrorCompact_t circularBufferReadMemoryFallback( void * const context,
                                                  memOffset_t const offset,
                                                  uint8_t * const buffer,
                                                  size_t const length,
                                                  size_t * const amountRead )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    if( FALLBACK_CONTEXT_INVALID( context ) || ( NULL == buffer ) || ( NULL == amountRead ) )
    {
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else
    {
        (void)memcpy( buffer, &( (uint8_t const *)context )[offset], length );
        *amountRead = length;
    }

    return ( retValue );
}

/**
 * @brief Default RAM write: copies lengthSizeBytes from buffer to context + offset.
 */
sErrorCompact_t circularBufferWriteMemoryFallback( void * const context,
                                                   memOffset_t const offset,
                                                   uint8_t const * const buffer,
                                                   size_t const lengthSizeBytes,
                                                   bool const verifyWrite )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;

    if( FALLBACK_CONTEXT_INVALID( context ) || ( NULL == buffer ) )
    {
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else
    {
        uint8_t * const target = &( (uint8_t *)context )[offset];
        (void)memcpy( target, buffer, lengthSizeBytes );
        if( ( true == verifyWrite ) && ( 0 != memcmp( target, buffer, lengthSizeBytes ) ) )
        {
            retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
        }
    }

    return ( retValue );
}

/**
 * @brief Default RAM clear: fills lengthSizeBytes at context + offset with emptyByteContents.
 */
sErrorCompact_t circularBufferMemoryClearFallback( void * const context,
                                                   memOffset_t const offset,
                                                   uint8_t const emptyByteContents,
                                                   size_t const lengthSizeBytes,
                                                   bool const verifyClear )
{
    sErrorCompact_t retValue = BLANK_ERROR_STRUCT;
    size_t i = 0U;

    if( FALLBACK_CONTEXT_INVALID( context ) )
    {
        retValue = CREATE_ERROR( ERROR_NULL_POINTER, NULL );
    }
    else
    {
        uint8_t * const target = &( (uint8_t *)context )[offset];
        (void)memset( target, emptyByteContents, lengthSizeBytes );
        if( true == verifyClear )
        {
            for( i = 0U; i < lengthSizeBytes; i++ )
            {
                if( target[i] != emptyByteContents )
                {
                    retValue = CREATE_ERROR( ERROR_INVALID_PARAMETER, NULL );
                    break;
                }
            }
        }
    }

    return ( retValue );
}

/************************ Static Function Implementations ***************/
/**
 * @brief Function to get the module ID of the circular buffer driver.
 */
static uint16_t getModuleId( void )
{
    return ( THIS->_driverControl._driverInfo._moduleID );
}

/**
 * @brief Function to get the module version string of the circular buffer driver.
 */
static uint8_t const * getModuleVersionString( void )
{
    return ( THIS->_driverControl._driverInfo._moduleVersionString );
}

/**
 * @brief Function to get the module version of the circular buffer driver.
 */
static sCommonVersionStruct_t getModuleVersion( void )
{
    return ( THIS->_driverControl._driverInfo._moduleVersion );
}

/**
 * @brief Function to get the module name of the circular buffer driver.
 */
static uint8_t const * getModuleName( void )
{
    return ( THIS->_driverControl._driverInfo._moduleName );
}

/**
 * @brief Function to check if the circular buffer driver is initialized.
 */
static bool isDriverInitialized( void )
{
    return ( THIS->_driverControl._driverInfo._isInitialized );
}



#ifdef __cplusplus
}  /* extern "C" */
#endif
