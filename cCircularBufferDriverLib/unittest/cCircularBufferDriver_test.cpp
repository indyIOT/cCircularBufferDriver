/** ***********************************************
 * @file cCircularBufferDriver_test.cpp
 * @brief Unit tests for the circular buffer driver: cCircularBufferDriver.c,
 *        cCircularBufferInit.c, cCircularBufferReset.c, cCircularBufferPush.c
 *        and cCircularBufferGet.c.
 * @author Anthony Garza
 * @copyright All rights reserved 2026
*************************************************/

#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <cstdarg>   // va_list, va_start, va_end
#include <cstdio>    // vsnprintf
#include <cstring>   // memset, memcmp
#include <cstdlib>   // free
#include <iostream>
#include <vector>
#include <utility>   // std::pair
#include "commonMacros.h"
#include "commonTypes.h"
#include "../publicInclude/cCircularBufferDriverPub.h"
#include "../publicInclude/cCircularBufferDriverConfig.h"
#include "../publicInclude/cCircularBufferDriverErrorCodes.h"
#include "../publicInclude/cCircularBufferDriverControlBlock.h"
#include "cCircularBufferDriver.h" /* private: memory fallbacks */
#if ( CIRCULAR_BUFFER_USE_MUTEX_DRIVER == DEF_TRUE )
#include "cMutexDriverPub.h"
#endif

using namespace std;

namespace
{
    sErrorCompact_t fakeCreateErrorCallback( uint16_t errorCode,
                                             uint16_t fileModuleEnum,
                                             uint16_t lineNumber,
                                             bool autoStoreError,
                                             uint8_t const * const errorMessage,
                                             uint8_t const * const moduleName )
    {
        (void)autoStoreError;
        (void)errorMessage;
        (void)moduleName;

        sErrorCompact_t retValue = { 0 };
        retValue._errorCode = errorCode;
        retValue._fileModuleEnum = fileModuleEnum;
        retValue._lineNumber = lineNumber;
        return retValue;
    }

    sErrorCompact_t fakeLogCallback( uint16_t moduleId,
                                     uint16_t line,
                                     eLoggingType_t type,
                                     const char *message, ... )
    {
        sErrorCompact_t retValue = { 0 };
        char buffer[256];

        va_list args;
        va_start( args, message );
        vsnprintf( buffer, sizeof( buffer ), message, args );
        va_end( args );

        cout << "[Module " << moduleId << ", Line " << line
             << ", Type " << type << "] " << buffer << endl;

        return retValue;
    }

    /** @brief Known-stable identifiers mirrored from cCircularBufferDriver.c (private #define/static there). */
    constexpr uint16_t kCircularBufferDriverModuleId = 56145U;
    const char * const kCircularBufferDriverModuleName = "cCircularBufferDriver";

    /**
     * @brief Fixture that gives every test a freshly-uninitialized driver.
     *        Relies on resetCircularBufferDriverForTest(), a UNIT_TESTS-only
     *        hook (see cCircularBufferDriverPub.h), because the driver's
     *        control struct is a file-scope static singleton with no
     *        production way to de-initialize it.
     */
    class CircularBufferDriverTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            resetCircularBufferDriverForTest();
        }

        sErrorCompact_t initValid()
        {
            return initCircularBufferDriver( (createErrorCallback_t)&fakeCreateErrorCallback,
                                             (logCallback_t)&fakeLogCallback );
        }
    };

} // namespace

/*****************************************************************************
 * initCircularBufferDriver()
 ****************************************************************************/

TEST_F( CircularBufferDriverTest, InitWithValidParametersSucceeds )
{
    EXPECT_EQ( ERROR_NONE, initValid()._errorCode );
}

TEST_F( CircularBufferDriverTest, InitWithNullCreateErrorCallbackFailsWithNullPointer )
{
    sErrorCompact_t errorInfo = initCircularBufferDriver( NULL, (logCallback_t)&fakeLogCallback );
    EXPECT_EQ( ERROR_NULL_POINTER, errorInfo._errorCode );
}

TEST_F( CircularBufferDriverTest, InitWithNullLogCallbackFailsWithNullPointer )
{
    sErrorCompact_t errorInfo = initCircularBufferDriver( (createErrorCallback_t)&fakeCreateErrorCallback, NULL );
    EXPECT_EQ( ERROR_NULL_POINTER, errorInfo._errorCode );
}

TEST_F( CircularBufferDriverTest, InitCalledTwiceReturnsAlreadyInitialized )
{
    ASSERT_EQ( ERROR_NONE, initValid()._errorCode );
    EXPECT_EQ( ERROR_ALREADY_INITIALIZED, initValid()._errorCode );
}

/*****************************************************************************
 * getCircularBufferDriverInfoAccessors()
 ****************************************************************************/

TEST_F( CircularBufferDriverTest, AccessorsReturnNonNullStruct )
{
    sCommonDriverAccessorStruct_t const * const accessors = getCircularBufferDriverInfoAccessors();

    ASSERT_NE( nullptr, accessors );
    EXPECT_NE( nullptr, accessors->getModuleIdFunction );
    EXPECT_NE( nullptr, accessors->getModuleVersionStringFunction );
    EXPECT_NE( nullptr, accessors->getModuleNameFunction );
    EXPECT_NE( nullptr, accessors->getModuleVersionFunction );
    EXPECT_NE( nullptr, accessors->isDriverInitializedFunction );
}

TEST_F( CircularBufferDriverTest, AccessorsReportModuleIdAndName )
{
    sCommonDriverAccessorStruct_t const * const accessors = getCircularBufferDriverInfoAccessors();

    EXPECT_EQ( kCircularBufferDriverModuleId, accessors->getModuleIdFunction() );
    EXPECT_STREQ( kCircularBufferDriverModuleName, reinterpret_cast<char const *>( accessors->getModuleNameFunction() ) );
}

TEST_F( CircularBufferDriverTest, AccessorsReportVersionInfoUsableForVersionChecking )
{
    sCommonDriverAccessorStruct_t const * const accessors = getCircularBufferDriverInfoAccessors();

    uint8_t const * const versionString = accessors->getModuleVersionStringFunction();
    ASSERT_NE( nullptr, versionString );
    string versionStr( reinterpret_cast<char const *>( versionString ) );
    EXPECT_GT( versionStr.size(), 0U );

    sCommonVersionStruct_t version = accessors->getModuleVersionFunction();
    EXPECT_EQ( STATIC_LIBRARY_BUILD, version._buildType ); // COMPILE_CIRCULAR_BUFFER_DRIVER_LIBRARY_STATIC is ON

    // An app might version-check via the structured major/minor/patch fields, or
    // by parsing/logging the human-readable string -- both should agree. The
    // generated string's format is "MAJOR.MINOR.PATCH.BUILDTYPE.TIMESTAMP".
    string expectedPrefix = to_string( version._major ) + "." +
                            to_string( version._minor ) + "." +
                            to_string( version._patch ) + ".";
    EXPECT_EQ( 0U, versionStr.rfind( expectedPrefix, 0U ) )
        << "version string '" << versionStr << "' did not start with '" << expectedPrefix << "'";
}

TEST_F( CircularBufferDriverTest, AccessorsIsDriverInitializedReflectsState )
{
    sCommonDriverAccessorStruct_t const * const accessors = getCircularBufferDriverInfoAccessors();

    EXPECT_FALSE( accessors->isDriverInitializedFunction() );
    ASSERT_EQ( ERROR_NONE, initValid()._errorCode );
    EXPECT_TRUE( accessors->isDriverInitializedFunction() );
}

/*****************************************************************************
 * Per-buffer API fixture
 ****************************************************************************/

namespace
{
    constexpr size_t kCapacity = 5U;

    constexpr uint16_t kDeviceErrorCode = 0x77U;

    /**
     * @brief Fake external memory device (think SPI flash / EEPROM). The circular
     *        buffer only ever hands it a context and an offset; the device owns
     *        where the region really starts (baseAddress), the same way a real
     *        flash driver would keep a 20+ bit address on a 16 bit part.
     */
    struct FakeDevice
    {
        uint32_t baseAddress = 100U;
        uint8_t bytes[256];
        int reads = 0;
        int writes = 0;
        int clears = 0;
        bool failReads = false;
        bool failWrites = false;
        bool failClears = false;
        bool shortReads = false;
        std::vector< std::pair< memOffset_t, size_t > > writeLog; /* offset, length */
    };

    sErrorCompact_t deviceRead( void * const context, memOffset_t const offset,
                                uint8_t * const buffer, size_t const length, size_t * const amountRead )
    {
        FakeDevice * const device = static_cast<FakeDevice *>( context );
        sErrorCompact_t retValue = { 0 };
        device->reads++;
        if( device->failReads )
        {
            retValue._errorCode = kDeviceErrorCode;
        }
        else
        {
            memcpy( buffer, &device->bytes[ device->baseAddress + offset ], length );
            *amountRead = device->shortReads ? ( length - 1U ) : length;
        }
        return retValue;
    }

    sErrorCompact_t deviceWrite( void * const context, memOffset_t const offset,
                                 uint8_t const * const buffer, size_t const length, bool const verifyWrite )
    {
        FakeDevice * const device = static_cast<FakeDevice *>( context );
        sErrorCompact_t retValue = { 0 };
        (void)verifyWrite;
        device->writes++;
        device->writeLog.push_back( std::make_pair( offset, length ) );
        if( device->failWrites )
        {
            retValue._errorCode = kDeviceErrorCode;
        }
        else
        {
            memcpy( &device->bytes[ device->baseAddress + offset ], buffer, length );
        }
        return retValue;
    }

    sErrorCompact_t deviceClear( void * const context, memOffset_t const offset,
                                 uint8_t const emptyByteContents, size_t const length, bool const verifyClear )
    {
        FakeDevice * const device = static_cast<FakeDevice *>( context );
        sErrorCompact_t retValue = { 0 };
        (void)verifyClear;
        device->clears++;
        if( device->failClears )
        {
            retValue._errorCode = kDeviceErrorCode;
        }
        else
        {
            memset( &device->bytes[ device->baseAddress + offset ], emptyByteContents, length );
        }
        return retValue;
    }

    /**
     * @brief Fixture for every circularBufferXxx() call. Brings up the
     *        circular buffer driver (and the mutex driver when mutexes are
     *        enabled, since mutexInit() refuses to run without it), and
     *        hands each test a zeroed control block plus a uint32_t backing
     *        store of kCapacity elements.
     */
    class CircularBufferTest : public ::testing::Test
    {
    protected:
        sCircularBufferControlBlock_t cb;
        uint32_t storage[ kCapacity ];
        FakeDevice device;

        void SetUp() override
        {
            resetCircularBufferDriverForTest();
            ASSERT_EQ( ERROR_NONE, initCircularBufferDriver( (createErrorCallback_t)&fakeCreateErrorCallback,
                                                             (logCallback_t)&fakeLogCallback )._errorCode );
#if ( CIRCULAR_BUFFER_USE_MUTEX_DRIVER == DEF_TRUE )
            resetMutexDriverForTest();
            ASSERT_EQ( ERROR_NONE, initMutexDriver( (createErrorCallback_t)&fakeCreateErrorCallback,
                                                    (logCallback_t)&fakeLogCallback,
                                                    NULL, NULL )._errorCode );
#endif
            memset( &cb, 0, sizeof( cb ) );
            memset( storage, 0xA5, sizeof( storage ) );
            memset( device.bytes, 0xCC, sizeof( device.bytes ) );
        }

        void TearDown() override
        {
            sCircularBufferControlBlockRaw_t * const raw = circularBufferGetRawControlBlock( &cb );
            if( raw->_isInitialized )
            {
#if ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE )
                (void)mutexDestroy( &raw->_writeMutex );
#endif
#if ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE )
                (void)mutexDestroy( &raw->_readMutex );
#endif
#if ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE )
                (void)mutexDestroy( &raw->_accessMutex );
#endif
#if ( ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) || ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE ) )
                if( raw->_isBufferAllocated )
                {
                    free( raw->_pBuffer );
                }
#endif
            }
        }

        sCircularBufferControlBlockRaw_t * raw()
        {
            return circularBufferGetRawControlBlock( &cb );
        }

        void initDefault()
        {
            ASSERT_EQ( ERROR_NONE, circularBufferInit( &cb, storage, kCapacity, sizeof( uint32_t ), NULL )._errorCode );
        }

        /** @brief Init the buffer on the fake external device instead of RAM. */
        void initDevice()
        {
            sMemoryInterface_t memory = { &device, &deviceRead, &deviceWrite, &deviceClear };
            ASSERT_EQ( ERROR_NONE, circularBufferInit( &cb, NULL, kCapacity, sizeof( uint32_t ), &memory )._errorCode );
        }

        /** @brief The uint32_t at element index i of the buffer region on the device. */
        uint32_t deviceElement( size_t i )
        {
            uint32_t value = 0U;
            memcpy( &value, &device.bytes[ device.baseAddress + ( i * sizeof( uint32_t ) ) ], sizeof( value ) );
            return value;
        }

        /** @brief Push values [first, first + count) in one call. */
        void pushRange( uint32_t first, size_t count )
        {
            std::vector<uint32_t> values( count );
            for( size_t i = 0U; i < count; i++ )
            {
                values[i] = first + (uint32_t)i;
            }
            ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, values.data(), count )._errorCode );
        }

        /** @brief Pop up to maxCount values and return what came out. */
        std::vector<uint32_t> popAll( size_t maxCount )
        {
            std::vector<uint32_t> out( maxCount, 0U );
            size_t copied = 0U;
            EXPECT_EQ( ERROR_NONE, circularBufferPop( &cb, out.data(), maxCount, &copied )._errorCode );
            out.resize( copied );
            return out;
        }

        size_t size()
        {
            size_t count = 0U;
            EXPECT_EQ( ERROR_NONE, circularBufferGetSize( &cb, &count )._errorCode );
            return count;
        }

        bool isFull()
        {
            bool full = false;
            EXPECT_EQ( ERROR_NONE, circularBufferIsFull( &cb, &full )._errorCode );
            return full;
        }

        bool isEmpty()
        {
            bool empty = false;
            EXPECT_EQ( ERROR_NONE, circularBufferIsEmpty( &cb, &empty )._errorCode );
            return empty;
        }

        /** @brief Every enabled mutex should be released once a call returns. */
        void expectAllMutexesUnlocked()
        {
#if ( CIRCULAR_BUFFER_USE_MUTEX_DRIVER == DEF_TRUE )
            bool locked = true;
#endif
#if ( CIRUCULAR_BUFFER_USE_WRITE_MUTEX == DEF_TRUE )
            locked = true;
            ASSERT_EQ( ERROR_NONE, mutexIsLocked( &raw()->_writeMutex, &locked )._errorCode );
            EXPECT_FALSE( locked ) << "write mutex left locked";
#endif
#if ( CIRCULAR_BUFFER_USE_READ_MUTEX == DEF_TRUE )
            locked = true;
            ASSERT_EQ( ERROR_NONE, mutexIsLocked( &raw()->_readMutex, &locked )._errorCode );
            EXPECT_FALSE( locked ) << "read mutex left locked";
#endif
#if ( CIRCULAR_BUFFER_USE_ACCESS_MUTEX == DEF_TRUE )
            locked = true;
            ASSERT_EQ( ERROR_NONE, mutexIsLocked( &raw()->_accessMutex, &locked )._errorCode );
            EXPECT_FALSE( locked ) << "access mutex left locked";
#endif
        }
    };

    using V = std::vector<uint32_t>;

} // namespace

/*****************************************************************************
 * circularBufferGetRawControlBlock() / circularBufferGetRawControlBlockConst()
 ****************************************************************************/

TEST_F( CircularBufferTest, RawControlBlockOfNullIsNull )
{
    EXPECT_EQ( nullptr, circularBufferGetRawControlBlock( NULL ) );
    EXPECT_EQ( nullptr, circularBufferGetRawControlBlockConst( NULL ) );
}

TEST_F( CircularBufferTest, RawControlBlockAliasesTheOpaqueHandle )
{
    EXPECT_EQ( (void *)&cb, (void *)circularBufferGetRawControlBlock( &cb ) );
    EXPECT_EQ( (void const *)&cb, (void const *)circularBufferGetRawControlBlockConst( &cb ) );
}

TEST_F( CircularBufferTest, OpaqueHandleIsSameSizeAsRawControlBlock )
{
    EXPECT_EQ( sizeof( sCircularBufferControlBlockRaw_t ), sizeof( sCircularBufferControlBlock_t ) );
}

/*****************************************************************************
 * circularBufferInit()
 ****************************************************************************/

TEST_F( CircularBufferTest, InitWithNullHandleFails )
{
    EXPECT_EQ( ERROR_NULL_POINTER,
               circularBufferInit( NULL, storage, kCapacity, sizeof( uint32_t ), NULL )._errorCode );
}

TEST_F( CircularBufferTest, InitWithZeroElementsFails )
{
    EXPECT_EQ( ERROR_INVALID_PARAMETER,
               circularBufferInit( &cb, storage, 0U, sizeof( uint32_t ), NULL )._errorCode );
    EXPECT_FALSE( raw()->_isInitialized );
}

TEST_F( CircularBufferTest, InitWithZeroElementSizeFails )
{
    EXPECT_EQ( ERROR_INVALID_PARAMETER,
               circularBufferInit( &cb, storage, kCapacity, 0U, NULL )._errorCode );
    EXPECT_FALSE( raw()->_isInitialized );
}

TEST_F( CircularBufferTest, InitTwiceReturnsAlreadyInitialized )
{
    initDefault();
    EXPECT_EQ( ERROR_ALREADY_INITIALIZED,
               circularBufferInit( &cb, storage, kCapacity, sizeof( uint32_t ), NULL )._errorCode );
}

TEST_F( CircularBufferTest, InitWithUserBufferSetsUpAnEmptyBuffer )
{
    initDefault();

    EXPECT_TRUE( raw()->_isInitialized );
    EXPECT_EQ( (void *)storage, raw()->_pBuffer );
    EXPECT_EQ( kCapacity, raw()->_bufferSizeInElements );
    EXPECT_EQ( sizeof( uint32_t ), raw()->_elementSizeInBytes );
    EXPECT_EQ( kCapacity * sizeof( uint32_t ), raw()->_bufferSizeInBytes );
    EXPECT_EQ( 0U, size() );
    EXPECT_TRUE( isEmpty() );
    EXPECT_FALSE( isFull() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, InitClearsTheUserBuffer )
{
    initDefault();
    for( size_t i = 0U; i < kCapacity; i++ )
    {
        EXPECT_EQ( 0U, storage[i] ) << "index " << i;
    }
}

TEST_F( CircularBufferTest, InitWithNullMemoryUsesRamBackendOnTheBuffer )
{
    initDefault();
    EXPECT_EQ( (void *)storage, raw()->_memory.context );
    EXPECT_EQ( (void *)&circularBufferReadMemoryFallback, (void *)raw()->_memory.read );
    EXPECT_EQ( (void *)&circularBufferWriteMemoryFallback, (void *)raw()->_memory.write );
    EXPECT_EQ( (void *)&circularBufferMemoryClearFallback, (void *)raw()->_memory.clear );
}

TEST_F( CircularBufferTest, InitCopiesTheMemoryInterface )
{
    {
        /* Interface goes out of scope right after Init: the buffer must keep its own copy. */
        sMemoryInterface_t memory = { &device, &deviceRead, &deviceWrite, &deviceClear };
        ASSERT_EQ( ERROR_NONE, circularBufferInit( &cb, NULL, kCapacity, sizeof( uint32_t ), &memory )._errorCode );
        memset( &memory, 0, sizeof( memory ) );
    }
    EXPECT_EQ( (void *)&device, raw()->_memory.context );
    EXPECT_EQ( (void *)&deviceRead, (void *)raw()->_memory.read );
    EXPECT_EQ( (void *)&deviceWrite, (void *)raw()->_memory.write );
    EXPECT_EQ( (void *)&deviceClear, (void *)raw()->_memory.clear );
    EXPECT_EQ( nullptr, raw()->_pBuffer );
#if ( ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) || ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_TRUE ) )
    EXPECT_FALSE( raw()->_isBufferAllocated ) << "an external backend must not allocate a RAM buffer";
#endif
}

TEST_F( CircularBufferTest, InitWithMemoryInterfaceMissingAFunctionFails )
{
    sMemoryInterface_t const missing[3] = { { &device, NULL, &deviceWrite, &deviceClear },
                                            { &device, &deviceRead, NULL, &deviceClear },
                                            { &device, &deviceRead, &deviceWrite, NULL } };
    for( sMemoryInterface_t const & memory : missing )
    {
        EXPECT_EQ( ERROR_NULL_POINTER,
                   circularBufferInit( &cb, NULL, kCapacity, sizeof( uint32_t ), &memory )._errorCode );
        EXPECT_FALSE( raw()->_isInitialized );
    }
}

TEST_F( CircularBufferTest, InitWithBothBufferAndMemoryInterfaceFails )
{
    sMemoryInterface_t memory = { &device, &deviceRead, &deviceWrite, &deviceClear };
    EXPECT_EQ( ERROR_INVALID_PARAMETER,
               circularBufferInit( &cb, storage, kCapacity, sizeof( uint32_t ), &memory )._errorCode );
    EXPECT_FALSE( raw()->_isInitialized );
}

TEST_F( CircularBufferTest, InitClearsOnlyItsRegionOfTheDevice )
{
    initDevice();
    EXPECT_EQ( 1, device.clears );
    for( size_t i = 0U; i < kCapacity * sizeof( uint32_t ); i++ )
    {
        EXPECT_EQ( 0U, device.bytes[ device.baseAddress + i ] ) << "region byte " << i;
    }
    EXPECT_EQ( 0xCCU, device.bytes[ device.baseAddress - 1U ] );
    EXPECT_EQ( 0xCCU, device.bytes[ device.baseAddress + ( kCapacity * sizeof( uint32_t ) ) ] );
}

TEST_F( CircularBufferTest, InitFailsWhenTheFirstClearFails )
{
    device.failClears = true;
    sMemoryInterface_t memory = { &device, &deviceRead, &deviceWrite, &deviceClear };
    EXPECT_EQ( kDeviceErrorCode,
               circularBufferInit( &cb, NULL, kCapacity, sizeof( uint32_t ), &memory )._errorCode );
    EXPECT_FALSE( raw()->_isInitialized );
}

#if ( ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE ) && ( CIRCULAR_BUFFER_ALLOW_MALLOC == DEF_TRUE ) && \
      ( CIRCULAR_BUFFER_USE_MEMMORY_POOL_ALLOCATOR == DEF_FALSE ) )
TEST_F( CircularBufferTest, InitWithNullBufferAllocatesOne )
{
    ASSERT_EQ( ERROR_NONE, circularBufferInit( &cb, NULL, kCapacity, sizeof( uint32_t ), NULL )._errorCode );
    EXPECT_NE( nullptr, raw()->_pBuffer );
    EXPECT_TRUE( raw()->_isBufferAllocated );
    EXPECT_EQ( raw()->_pBuffer, raw()->_memory.context );

    /* The allocated buffer is usable end to end. */
    pushRange( 1U, 3U );
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, InitWithUserBufferDoesNotMarkItAllocated )
{
    initDefault();
    EXPECT_FALSE( raw()->_isBufferAllocated );
}
#endif

/*****************************************************************************
 * circularBufferReset()
 ****************************************************************************/

TEST_F( CircularBufferTest, ResetWithNullHandleFails )
{
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferReset( NULL )._errorCode );
}

TEST_F( CircularBufferTest, ResetUninitializedFails )
{
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferReset( &cb )._errorCode );
}

TEST_F( CircularBufferTest, ResetEmptiesAFullBufferAndClearsStorage )
{
    initDefault();
    pushRange( 10U, kCapacity );
    ASSERT_TRUE( isFull() );

    EXPECT_EQ( ERROR_NONE, circularBufferReset( &cb )._errorCode );

    EXPECT_EQ( 0U, size() );
    EXPECT_TRUE( isEmpty() );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( 0U, raw()->_headIndex );
    EXPECT_EQ( 0U, raw()->_tailIndex );
    for( size_t i = 0U; i < kCapacity; i++ )
    {
        EXPECT_EQ( 0U, storage[i] ) << "index " << i;
    }
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, BufferIsUsableAfterReset )
{
    initDefault();
    pushRange( 1U, 3U );
    ASSERT_EQ( ERROR_NONE, circularBufferReset( &cb )._errorCode );

    pushRange( 7U, 2U );
    EXPECT_EQ( V( { 7U, 8U } ), popAll( kCapacity ) );
}

/*****************************************************************************
 * circularBufferPush()
 ****************************************************************************/

TEST_F( CircularBufferTest, PushWithNullHandleFails )
{
    uint32_t value = 1U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPush( NULL, &value, 1U )._errorCode );
}

TEST_F( CircularBufferTest, PushUninitializedFails )
{
    uint32_t value = 1U;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferPush( &cb, &value, 1U )._errorCode );
}

TEST_F( CircularBufferTest, PushZeroCountFails )
{
    initDefault();
    uint32_t value = 1U;
    EXPECT_EQ( ERROR_INVALID_PARAMETER, circularBufferPush( &cb, &value, 0U )._errorCode );
    EXPECT_EQ( 0U, size() );
}

#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
TEST_F( CircularBufferTest, PushNullDataFails )
{
    initDefault();
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPush( &cb, NULL, 1U )._errorCode );
    EXPECT_EQ( 0U, size() );
}
#endif

TEST_F( CircularBufferTest, PushOneItem )
{
    initDefault();
    uint32_t value = 42U;
    ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, &value, 1U )._errorCode );

    EXPECT_EQ( 1U, size() );
    EXPECT_FALSE( isEmpty() );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( 42U, storage[0] );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushOneItemAtATimeUntilFull )
{
    initDefault();
    for( uint32_t i = 0U; i < kCapacity; i++ )
    {
        ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, &i, 1U )._errorCode );
        EXPECT_EQ( i + 1U, size() );
    }
    EXPECT_TRUE( isFull() );
    EXPECT_EQ( V( { 0U, 1U, 2U, 3U, 4U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, PushOneItemWhenFullOverwritesOldest )
{
    initDefault();
    pushRange( 1U, kCapacity );
    uint32_t value = 99U;
    ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, &value, 1U )._errorCode );

    EXPECT_TRUE( isFull() );
    EXPECT_EQ( kCapacity, size() );
    EXPECT_EQ( V( { 2U, 3U, 4U, 5U, 99U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushManyWithoutWrap )
{
    initDefault();
    pushRange( 1U, 3U );

    EXPECT_EQ( 3U, size() );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( 3U, raw()->_headIndex );
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushManyThatExactlyFillsMarksFull )
{
    initDefault();
    pushRange( 1U, kCapacity );

    EXPECT_TRUE( isFull() );
    EXPECT_FALSE( isEmpty() );
    EXPECT_EQ( kCapacity, size() );
    EXPECT_EQ( 0U, raw()->_headIndex ) << "head should wrap to 0 when the push ends at the end of storage";
    EXPECT_EQ( V( { 1U, 2U, 3U, 4U, 5U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushManyEndingExactlyAtEndOfStorageWrapsHead )
{
    initDefault();
    pushRange( 1U, 2U );
    (void)popAll( 2U );          /* head = tail = 2 */
    pushRange( 10U, 3U );        /* writes indexes 2..4, head must go to 0 */

    EXPECT_EQ( 0U, raw()->_headIndex );
    EXPECT_EQ( 3U, size() );
    EXPECT_EQ( V( { 10U, 11U, 12U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, PushManyWrapsAroundTheEnd )
{
    initDefault();
    pushRange( 1U, 3U );
    (void)popAll( 3U );          /* head = tail = 3 */
    pushRange( 20U, 4U );        /* writes indexes 3, 4, 0, 1 */

    EXPECT_EQ( 2U, raw()->_headIndex );
    EXPECT_EQ( 4U, size() );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( 20U, storage[3] );
    EXPECT_EQ( 21U, storage[4] );
    EXPECT_EQ( 22U, storage[0] );
    EXPECT_EQ( 23U, storage[1] );
    EXPECT_EQ( V( { 20U, 21U, 22U, 23U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushManyThatOverflowsKeepsNewestInOrder )
{
    initDefault();
    pushRange( 1U, 3U );         /* 1 2 3, two free */
    pushRange( 10U, 3U );        /* one more than fits: 1 is dropped */

    EXPECT_TRUE( isFull() );
    EXPECT_EQ( kCapacity, size() );
    EXPECT_EQ( V( { 2U, 3U, 10U, 11U, 12U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushManyThatOverflowsAndWrapsKeepsNewestInOrder )
{
    initDefault();
    pushRange( 1U, 3U );
    (void)popAll( 1U );          /* 2 3, tail = 1, head = 3 */
    pushRange( 10U, 4U );        /* 3 free, push 4: 2 is dropped, write wraps */

    EXPECT_TRUE( isFull() );
    EXPECT_EQ( V( { 3U, 10U, 11U, 12U, 13U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, PushMoreThanCapacityKeepsTheLastCapacityItems )
{
    initDefault();
    pushRange( 1U, 2U );         /* pre-existing data is discarded */
    pushRange( 100U, kCapacity + 3U );

    EXPECT_TRUE( isFull() );
    EXPECT_EQ( kCapacity, size() );
    EXPECT_EQ( V( { 103U, 104U, 105U, 106U, 107U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushAndPopNonWordSizedElements )
{
    struct Rgb { uint8_t r, g, b; };
    static_assert( sizeof( Rgb ) == 3U, "test needs a 3 byte element" );
    Rgb rgbStorage[4];
    ASSERT_EQ( ERROR_NONE, circularBufferInit( &cb, rgbStorage, 4U, sizeof( Rgb ), NULL )._errorCode );

    Rgb first[3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } };
    ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, first, 3U )._errorCode );
    Rgb out[4] = {};
    size_t copied = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPop( &cb, out, 2U, &copied )._errorCode );
    ASSERT_EQ( 2U, copied );

    Rgb second[3] = { { 10, 11, 12 }, { 13, 14, 15 }, { 16, 17, 18 } };   /* wraps */
    ASSERT_EQ( ERROR_NONE, circularBufferPush( &cb, second, 3U )._errorCode );
    ASSERT_EQ( ERROR_NONE, circularBufferPop( &cb, out, 4U, &copied )._errorCode );
    ASSERT_EQ( 4U, copied );

    uint8_t const expected[12] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 };
    EXPECT_EQ( 0, memcmp( expected, out, sizeof( expected ) ) );
}

/*****************************************************************************
 * circularBufferPop()
 ****************************************************************************/

TEST_F( CircularBufferTest, PopWithNullHandleFails )
{
    uint32_t out = 0U;
    size_t copied = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPop( NULL, &out, 1U, &copied )._errorCode );
}

TEST_F( CircularBufferTest, PopWithNullAmountFails )
{
    initDefault();
    uint32_t out = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPop( &cb, &out, 1U, NULL )._errorCode );
}

TEST_F( CircularBufferTest, PopUninitializedFails )
{
    uint32_t out = 0U;
    size_t copied = 0U;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferPop( &cb, &out, 1U, &copied )._errorCode );
}

TEST_F( CircularBufferTest, PopZeroLengthFails )
{
    initDefault();
    uint32_t out = 0U;
    size_t copied = 0U;
    EXPECT_EQ( ERROR_INVALID_PARAMETER, circularBufferPop( &cb, &out, 0U, &copied )._errorCode );
}

#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
TEST_F( CircularBufferTest, PopNullDataFails )
{
    initDefault();
    size_t copied = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPop( &cb, NULL, 1U, &copied )._errorCode );
}
#endif

TEST_F( CircularBufferTest, PopFromEmptyCopiesNothing )
{
    initDefault();
    uint32_t out = 0xDEADBEEFU;
    size_t copied = 99U;
    EXPECT_EQ( ERROR_NONE, circularBufferPop( &cb, &out, 1U, &copied )._errorCode );
    EXPECT_EQ( 0U, copied );
    EXPECT_EQ( 0xDEADBEEFU, out );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PopManyFromEmptyCopiesNothing )
{
    initDefault();
    uint32_t out[3] = { 7U, 7U, 7U };
    size_t copied = 99U;
    EXPECT_EQ( ERROR_NONE, circularBufferPop( &cb, out, 3U, &copied )._errorCode );
    EXPECT_EQ( 0U, copied );
    EXPECT_EQ( 0U, size() );
}

TEST_F( CircularBufferTest, PopOneItem )
{
    initDefault();
    pushRange( 5U, 2U );
    uint32_t out = 0U;
    size_t copied = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPop( &cb, &out, 1U, &copied )._errorCode );

    EXPECT_EQ( 1U, copied );
    EXPECT_EQ( 5U, out );
    EXPECT_EQ( 1U, size() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PopManyWithoutWrap )
{
    initDefault();
    pushRange( 1U, 4U );
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( 3U ) );
    EXPECT_EQ( 1U, size() );
    EXPECT_EQ( 3U, raw()->_tailIndex );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PopMoreThanAvailableClampsToSize )
{
    initDefault();
    pushRange( 1U, 3U );
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( kCapacity ) );
    EXPECT_TRUE( isEmpty() );
}

TEST_F( CircularBufferTest, PopWhenOnlyOneAvailableReturnsOne )
{
    initDefault();
    pushRange( 9U, 1U );
    EXPECT_EQ( V( { 9U } ), popAll( 4U ) );
    EXPECT_TRUE( isEmpty() );
}

TEST_F( CircularBufferTest, PopFromFullClearsFull )
{
    initDefault();
    pushRange( 1U, kCapacity );
    ASSERT_TRUE( isFull() );
    EXPECT_EQ( V( { 1U, 2U } ), popAll( 2U ) );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( kCapacity - 2U, size() );
}

TEST_F( CircularBufferTest, PopOneFromFullClearsFull )
{
    initDefault();
    pushRange( 1U, kCapacity );
    EXPECT_EQ( V( { 1U } ), popAll( 1U ) );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( kCapacity - 1U, size() );
}

TEST_F( CircularBufferTest, PopAllFromFullLeavesEmpty )
{
    initDefault();
    pushRange( 1U, kCapacity );
    EXPECT_EQ( V( { 1U, 2U, 3U, 4U, 5U } ), popAll( kCapacity ) );
    EXPECT_TRUE( isEmpty() );
    EXPECT_FALSE( isFull() );
    EXPECT_EQ( 0U, size() );
    EXPECT_EQ( 0U, raw()->_tailIndex ) << "tail should wrap to 0 when the pop ends at the end of storage";
}

TEST_F( CircularBufferTest, PopEndingExactlyAtEndOfStorageWrapsTail )
{
    initDefault();
    pushRange( 1U, 3U );
    (void)popAll( 3U );          /* tail = 3 */
    pushRange( 10U, 4U );        /* indexes 3, 4, 0, 1 */
    EXPECT_EQ( V( { 10U, 11U } ), popAll( 2U ) );   /* ends at index 4 */

    EXPECT_EQ( 0U, raw()->_tailIndex );
    EXPECT_EQ( 2U, size() );
    EXPECT_EQ( V( { 12U, 13U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, PopManyWrapsAroundTheEnd )
{
    initDefault();
    pushRange( 1U, 4U );
    (void)popAll( 3U );          /* 4 left at index 3, tail = 3 */
    pushRange( 5U, 3U );         /* indexes 4, 0, 1 */

    EXPECT_EQ( V( { 4U, 5U, 6U, 7U } ), popAll( kCapacity ) );
    EXPECT_EQ( 2U, raw()->_tailIndex );
    EXPECT_TRUE( isEmpty() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PopWrapWithUnevenSplitLeavesTailAfterLastItemRead )
{
    /* One item before the wrap, two after: tail must land on 2, not on the pre-wrap count. */
    initDefault();
    pushRange( 1U, 4U );
    (void)popAll( 4U );          /* head = tail = 4 */
    pushRange( 10U, 4U );        /* indexes 4, 0, 1, 2 */
    EXPECT_EQ( V( { 10U, 11U, 12U } ), popAll( 3U ) );

    EXPECT_EQ( 2U, raw()->_tailIndex );
    EXPECT_EQ( 1U, size() );
    EXPECT_EQ( V( { 13U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, InterleavedPushAndPopStayFifo )
{
    initDefault();
    std::vector<uint32_t> expected;
    std::vector<uint32_t> actual;
    uint32_t next = 0U;

    /* Mix of batch sizes so every wrap position gets hit. */
    size_t const pushSizes[] = { 2U, 3U, 1U, 4U, 2U, 3U, 1U, 2U };
    size_t const popSizes[]  = { 1U, 3U, 2U, 2U, 4U, 1U, 3U, 2U };
    for( size_t round = 0U; round < 8U; round++ )
    {
        pushRange( next, pushSizes[round] );
        for( size_t i = 0U; i < pushSizes[round]; i++ )
        {
            expected.push_back( next++ );
        }
        V got = popAll( popSizes[round] );
        actual.insert( actual.end(), got.begin(), got.end() );
    }
    V rest = popAll( kCapacity );
    actual.insert( actual.end(), rest.begin(), rest.end() );

    EXPECT_EQ( expected, actual );
    expectAllMutexesUnlocked();
}

/*****************************************************************************
 * circularBufferPeek()
 ****************************************************************************/

TEST_F( CircularBufferTest, PeekWithNullHandleFails )
{
    uint32_t out = 0U;
    size_t peeked = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPeek( NULL, &out, 1U, &peeked )._errorCode );
}

TEST_F( CircularBufferTest, PeekWithNullAmountFails )
{
    initDefault();
    uint32_t out = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPeek( &cb, &out, 1U, NULL )._errorCode );
}

TEST_F( CircularBufferTest, PeekUninitializedFails )
{
    uint32_t out = 0U;
    size_t peeked = 0U;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferPeek( &cb, &out, 1U, &peeked )._errorCode );
}

TEST_F( CircularBufferTest, PeekZeroLengthFails )
{
    initDefault();
    uint32_t out = 0U;
    size_t peeked = 0U;
    EXPECT_EQ( ERROR_INVALID_PARAMETER, circularBufferPeek( &cb, &out, 0U, &peeked )._errorCode );
}

#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
TEST_F( CircularBufferTest, PeekNullDataFails )
{
    initDefault();
    size_t peeked = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferPeek( &cb, NULL, 1U, &peeked )._errorCode );
}
#endif

TEST_F( CircularBufferTest, PeekFromEmptyCopiesNothing )
{
    initDefault();
    uint32_t out = 0xDEADBEEFU;
    size_t peeked = 99U;
    EXPECT_EQ( ERROR_NONE, circularBufferPeek( &cb, &out, 1U, &peeked )._errorCode );
    EXPECT_EQ( 0U, peeked );
    EXPECT_EQ( 0xDEADBEEFU, out );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PeekOneDoesNotRemove )
{
    initDefault();
    pushRange( 3U, 2U );
    uint32_t out = 0U;
    size_t peeked = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPeek( &cb, &out, 1U, &peeked )._errorCode );

    EXPECT_EQ( 1U, peeked );
    EXPECT_EQ( 3U, out );
    EXPECT_EQ( 2U, size() );
    EXPECT_EQ( V( { 3U, 4U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PeekManyDoesNotRemoveAndClampsToSize )
{
    initDefault();
    pushRange( 1U, 3U );
    uint32_t out[kCapacity] = {};
    size_t peeked = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPeek( &cb, out, kCapacity, &peeked )._errorCode );

    EXPECT_EQ( 3U, peeked );
    EXPECT_EQ( V( { 1U, 2U, 3U } ), V( out, out + peeked ) );
    EXPECT_EQ( 3U, size() );
    EXPECT_EQ( 0U, raw()->_tailIndex );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PeekManyWrapsAroundTheEnd )
{
    initDefault();
    pushRange( 1U, 4U );
    (void)popAll( 3U );          /* 4 at index 3 */
    pushRange( 5U, 3U );         /* indexes 4, 0, 1 */

    uint32_t out[kCapacity] = {};
    size_t peeked = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPeek( &cb, out, kCapacity, &peeked )._errorCode );

    EXPECT_EQ( 4U, peeked );
    EXPECT_EQ( V( { 4U, 5U, 6U, 7U } ), V( out, out + peeked ) );
    EXPECT_EQ( 4U, size() );
    EXPECT_EQ( V( { 4U, 5U, 6U, 7U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, PeekFullBufferLeavesItFull )
{
    initDefault();
    pushRange( 1U, kCapacity );
    uint32_t out[kCapacity] = {};
    size_t peeked = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPeek( &cb, out, kCapacity, &peeked )._errorCode );

    EXPECT_EQ( kCapacity, peeked );
    EXPECT_EQ( V( { 1U, 2U, 3U, 4U, 5U } ), V( out, out + peeked ) );
    EXPECT_TRUE( isFull() );
}

/*****************************************************************************
 * circularBufferIsEmpty() / circularBufferIsFull() / circularBufferGetSize()
 ****************************************************************************/

TEST_F( CircularBufferTest, IsEmptyNullArgumentsFail )
{
    initDefault();
    bool empty = false;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferIsEmpty( NULL, &empty )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferIsEmpty( &cb, NULL )._errorCode );
}

TEST_F( CircularBufferTest, IsEmptyUninitializedFails )
{
    bool empty = false;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferIsEmpty( &cb, &empty )._errorCode );
}

TEST_F( CircularBufferTest, IsEmptyTracksContents )
{
    initDefault();
    EXPECT_TRUE( isEmpty() );
    pushRange( 1U, 1U );
    EXPECT_FALSE( isEmpty() );
    pushRange( 2U, kCapacity );  /* full: head == tail but not empty */
    EXPECT_FALSE( isEmpty() );
    (void)popAll( kCapacity );
    EXPECT_TRUE( isEmpty() );
}

TEST_F( CircularBufferTest, IsFullNullArgumentsFail )
{
    initDefault();
    bool full = false;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferIsFull( NULL, &full )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferIsFull( &cb, NULL )._errorCode );
}

TEST_F( CircularBufferTest, IsFullUninitializedFails )
{
    bool full = false;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferIsFull( &cb, &full )._errorCode );
}

TEST_F( CircularBufferTest, IsFullTracksContents )
{
    initDefault();
    EXPECT_FALSE( isFull() );
    pushRange( 1U, kCapacity - 1U );
    EXPECT_FALSE( isFull() );
    pushRange( 9U, 1U );
    EXPECT_TRUE( isFull() );
    (void)popAll( 1U );
    EXPECT_FALSE( isFull() );
}

TEST_F( CircularBufferTest, GetSizeNullArgumentsFail )
{
    initDefault();
    size_t count = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferGetSize( NULL, &count )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferGetSize( &cb, NULL )._errorCode );
}

TEST_F( CircularBufferTest, GetSizeUninitializedFails )
{
    size_t count = 0U;
    EXPECT_EQ( ERROR_UNINITIALIZED, circularBufferGetSize( &cb, &count )._errorCode );
}

TEST_F( CircularBufferTest, GetSizeTracksContentsAcrossWrap )
{
    initDefault();
    EXPECT_EQ( 0U, size() );
    pushRange( 1U, 4U );
    EXPECT_EQ( 4U, size() );
    (void)popAll( 3U );
    EXPECT_EQ( 1U, size() );
    pushRange( 5U, 3U );         /* head wraps behind tail */
    EXPECT_LT( raw()->_headIndex, raw()->_tailIndex );
    EXPECT_EQ( 4U, size() );
    pushRange( 8U, 1U );
    EXPECT_EQ( kCapacity, size() );
}

/*****************************************************************************
 * External memory backend: every byte goes through context + offset
 ****************************************************************************/

TEST_F( CircularBufferTest, DeviceBackendStoresDataOnTheDeviceOnly )
{
    initDevice();
    pushRange( 1U, 3U );

    EXPECT_EQ( 1U, deviceElement( 0U ) );
    EXPECT_EQ( 2U, deviceElement( 1U ) );
    EXPECT_EQ( 3U, deviceElement( 2U ) );
    for( uint32_t word : storage )
    {
        EXPECT_EQ( 0xA5A5A5A5U, word ) << "RAM buffer must not be touched";
    }
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( kCapacity ) );
    EXPECT_TRUE( isEmpty() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, DeviceBackendGetsElementOffsetsNotAddresses )
{
    initDevice();
    pushRange( 1U, 2U );         /* elements 0, 1 */
    pushRange( 3U, 1U );         /* element 2 */

    ASSERT_EQ( 2U, device.writeLog.size() );
    EXPECT_EQ( 0U, device.writeLog[0].first );
    EXPECT_EQ( 2U * sizeof( uint32_t ), device.writeLog[0].second );
    EXPECT_EQ( 2U * sizeof( uint32_t ), device.writeLog[1].first );
    EXPECT_EQ( sizeof( uint32_t ), device.writeLog[1].second );
}

TEST_F( CircularBufferTest, DeviceBackendWrapSplitsIntoTwoTransfers )
{
    initDevice();
    pushRange( 1U, 3U );
    (void)popAll( 3U );          /* head = tail = 3 */
    device.writeLog.clear();
    int const readsBefore = device.reads;

    pushRange( 10U, 4U );        /* elements 3, 4 then 0, 1 */
    ASSERT_EQ( 2U, device.writeLog.size() );
    EXPECT_EQ( 3U * sizeof( uint32_t ), device.writeLog[0].first );
    EXPECT_EQ( 2U * sizeof( uint32_t ), device.writeLog[0].second );
    EXPECT_EQ( 0U, device.writeLog[1].first );
    EXPECT_EQ( 2U * sizeof( uint32_t ), device.writeLog[1].second );

    EXPECT_EQ( V( { 10U, 11U, 12U, 13U } ), popAll( kCapacity ) );
    EXPECT_EQ( readsBefore + 2, device.reads );
}

TEST_F( CircularBufferTest, DeviceBackendPeekAndOverflowWork )
{
    initDevice();
    pushRange( 1U, kCapacity + 2U );   /* only 3..7 survive */
    uint32_t out[kCapacity] = {};
    size_t peeked = 0U;
    ASSERT_EQ( ERROR_NONE, circularBufferPeek( &cb, out, kCapacity, &peeked )._errorCode );
    EXPECT_EQ( V( { 3U, 4U, 5U, 6U, 7U } ), V( out, out + peeked ) );
    EXPECT_TRUE( isFull() );
}

TEST_F( CircularBufferTest, DeviceBackendResetClearsThroughTheDevice )
{
    initDevice();
    pushRange( 1U, 3U );
    int const clearsBefore = device.clears;

    ASSERT_EQ( ERROR_NONE, circularBufferReset( &cb )._errorCode );
    EXPECT_EQ( clearsBefore + 1, device.clears );
    EXPECT_EQ( 0U, deviceElement( 0U ) );
    EXPECT_TRUE( isEmpty() );
}

TEST_F( CircularBufferTest, DeviceWriteErrorIsReturnedAndNothingIsStored )
{
    initDevice();
    pushRange( 1U, 2U );
    uint32_t const headBefore = raw()->_headIndex;
    device.failWrites = true;

    uint32_t values[2] = { 8U, 9U };
    EXPECT_EQ( kDeviceErrorCode, circularBufferPush( &cb, values, 2U )._errorCode );
    EXPECT_EQ( 2U, size() );
    EXPECT_EQ( headBefore, raw()->_headIndex );
    expectAllMutexesUnlocked();

    device.failWrites = false;
    EXPECT_EQ( V( { 1U, 2U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, DeviceWriteErrorWhenOverflowingLeavesBufferIntact )
{
    initDevice();
    pushRange( 1U, 3U );
    device.failWrites = true;

    uint32_t values[kCapacity + 1U] = {};
    EXPECT_EQ( kDeviceErrorCode, circularBufferPush( &cb, values, kCapacity + 1U )._errorCode );
    EXPECT_EQ( 3U, size() );
    EXPECT_FALSE( isFull() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, DeviceReadErrorIsReturnedAndNothingIsConsumed )
{
    initDevice();
    pushRange( 1U, 3U );
    device.failReads = true;

    uint32_t out[kCapacity] = {};
    size_t copied = 99U;
    EXPECT_EQ( kDeviceErrorCode, circularBufferPop( &cb, out, kCapacity, &copied )._errorCode );
    EXPECT_EQ( 0U, copied );
    EXPECT_EQ( 3U, size() );
    EXPECT_EQ( kDeviceErrorCode, circularBufferPeek( &cb, out, 1U, &copied )._errorCode );
    EXPECT_EQ( 0U, copied );
    expectAllMutexesUnlocked();

    device.failReads = false;
    EXPECT_EQ( V( { 1U, 2U, 3U } ), popAll( kCapacity ) );
}

TEST_F( CircularBufferTest, DeviceShortReadIsAnErrorAndNothingIsConsumed )
{
    initDevice();
    pushRange( 1U, 2U );
    device.shortReads = true;

    uint32_t out[2] = {};
    size_t copied = 99U;
    EXPECT_EQ( CIRCULAR_BUFFER_MEMORY_SHORT_READ, circularBufferPop( &cb, out, 2U, &copied )._errorCode );
    EXPECT_EQ( 0U, copied );
    EXPECT_EQ( 2U, size() );
    expectAllMutexesUnlocked();
}

/*****************************************************************************
 * RAM memory fallbacks (cCircularBufferDriver.c)
 *
 * context is the RAM base pointer and offset a byte offset into it, so these
 * work with full width pointers on any host, 64 bit included.
 ****************************************************************************/

#if ( CIRCULAR_BUFFER_ALLOW_ADDRESS_0 == DEF_FALSE )
TEST_F( CircularBufferTest, FallbacksRejectNullContext )
{
    uint8_t buffer[4] = {};
    size_t amountRead = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferReadMemoryFallback( NULL, 0U, buffer, 4U, &amountRead )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferWriteMemoryFallback( NULL, 0U, buffer, 4U, false )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferMemoryClearFallback( NULL, 0U, 0U, 4U, false )._errorCode );
}
#endif

TEST_F( CircularBufferTest, ReadFallbackRejectsNullArguments )
{
    uint8_t region[4] = {};
    uint8_t buffer[4] = {};
    size_t amountRead = 0U;
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferReadMemoryFallback( region, 0U, NULL, 4U, &amountRead )._errorCode );
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferReadMemoryFallback( region, 0U, buffer, 4U, NULL )._errorCode );
}

TEST_F( CircularBufferTest, WriteFallbackRejectsNullBuffer )
{
    uint8_t region[4] = {};
    EXPECT_EQ( ERROR_NULL_POINTER, circularBufferWriteMemoryFallback( region, 0U, NULL, 4U, false )._errorCode );
}

TEST_F( CircularBufferTest, MemoryFallbacksCopyAndClearAtAnOffset )
{
    uint8_t region[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t const source[4] = { 1, 2, 3, 4 };
    uint8_t readBack[4] = {};
    size_t amountRead = 0U;

    EXPECT_EQ( ERROR_NONE, circularBufferWriteMemoryFallback( region, 2U, source, 4U, true )._errorCode );
    uint8_t const afterWrite[8] = { 0, 0, 1, 2, 3, 4, 0, 0 };
    EXPECT_EQ( 0, memcmp( afterWrite, region, sizeof( region ) ) );

    EXPECT_EQ( ERROR_NONE, circularBufferReadMemoryFallback( region, 2U, readBack, 4U, &amountRead )._errorCode );
    EXPECT_EQ( 4U, amountRead );
    EXPECT_EQ( 0, memcmp( source, readBack, 4U ) );

    EXPECT_EQ( ERROR_NONE, circularBufferMemoryClearFallback( region, 3U, 0xEEU, 2U, true )._errorCode );
    uint8_t const afterClear[8] = { 0, 0, 1, 0xEE, 0xEE, 4, 0, 0 };
    EXPECT_EQ( 0, memcmp( afterClear, region, sizeof( region ) ) );
}

TEST_F( CircularBufferTest, MemoryOffsetTypeCanIndexAnyRamObject )
{
    EXPECT_GE( sizeof( memOffset_t ), sizeof( size_t ) );
}

/*****************************************************************************
 * Calls from interrupt context (CIRCULAR_BUFFER_ALLOW_ISR_CALLS)
 *
 * Built three ways (see cCircularBufferDriverLib/CMakeLists.txt):
 *   cCircularBufferDriverTest           -- ISR calls off: rejected
 *   cCircularBufferDriverIsrTryLockTest -- on, ISR try-locks: busy if held
 *   cCircularBufferDriverIsrSkipTest    -- on, ISR skips the mutexes
 * On desktop CRITICAL_ENTER()/CRITICAL_EXIT() are no-ops, so the skip mode's
 * interrupts-off guard itself can't be exercised here -- only that the ISR
 * goes around the mutexes.
 ****************************************************************************/
#if ( CIRCULAR_BUFFER_USE_MUTEX_DRIVER == DEF_TRUE )

#if ( CIRCULAR_BUFFER_REJECT_ISR_CALLS == DEF_TRUE )

TEST_F( CircularBufferTest, EveryOperationFromIsrIsRejectedWhenNotAllowed )
{
    initDefault();
    pushRange( 1U, 2U );

    uint32_t value = 99U;
    uint32_t out[ kCapacity ] = { 0 };
    size_t copied = 123U;

    IRQ_ENTER( 5U );
    sErrorCompact_t const pushError = circularBufferPush( &cb, &value, 1U );
    sErrorCompact_t const popError = circularBufferPop( &cb, out, kCapacity, &copied );
    sErrorCompact_t const peekError = circularBufferPeek( &cb, out, kCapacity, &copied );
    sErrorCompact_t const resetError = circularBufferReset( &cb );
    IRQ_EXIT();

    EXPECT_EQ( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, pushError._errorCode );
    EXPECT_EQ( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, popError._errorCode );
    EXPECT_EQ( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, peekError._errorCode );
    EXPECT_EQ( CIRCULAR_BUFFER_ISR_CALL_NOT_ALLOWED, resetError._errorCode );

    EXPECT_EQ( 2U, size() ) << "rejected calls must not touch the buffer";
    EXPECT_EQ( V( { 1U, 2U } ), popAll( kCapacity ) );
    expectAllMutexesUnlocked();
}

#elif ( CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES == DEF_FALSE )
/* ISR calls allowed, and the mutex driver lets an ISR try-lock. */

TEST_F( CircularBufferTest, PushAndPopFromIsrWorkWhenMutexesAreFree )
{
    initDefault();

    uint32_t value = 42U;
    uint32_t out = 0U;
    size_t copied = 0U;

    IRQ_ENTER( 5U );
    EXPECT_EQ( ERROR_NONE, circularBufferPush( &cb, &value, 1U )._errorCode );
    EXPECT_EQ( ERROR_NONE, circularBufferPop( &cb, &out, 1U, &copied )._errorCode );
    IRQ_EXIT();

    EXPECT_EQ( 1U, copied );
    EXPECT_EQ( 42U, out );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushFromIsrWhileWriteMutexHeldReturnsBusy )
{
    initDefault();
    ASSERT_EQ( ERROR_NONE, mutexLock( &raw()->_writeMutex, 0U )._errorCode );

    uint32_t value = 42U;
    IRQ_ENTER( 5U );
    sErrorCompact_t const errorInfo = circularBufferPush( &cb, &value, 1U );
    IRQ_EXIT();

    EXPECT_EQ( CIRCULAR_BUFFER_BUSY, errorInfo._errorCode );
    ASSERT_EQ( ERROR_NONE, mutexUnlock( &raw()->_writeMutex )._errorCode );
    EXPECT_EQ( 0U, size() ) << "a busy push must not write anything";
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushFromIsrWhileAccessMutexHeldReturnsBusyAndReleasesWriteMutex )
{
    /* The push gets the write mutex, then finds the access mutex held. It
       must report busy and give the write mutex back on the way out. */
    initDefault();
    ASSERT_EQ( ERROR_NONE, mutexLock( &raw()->_accessMutex, 0U )._errorCode );

    uint32_t value = 42U;
    IRQ_ENTER( 5U );
    sErrorCompact_t const errorInfo = circularBufferPush( &cb, &value, 1U );
    IRQ_EXIT();

    EXPECT_EQ( CIRCULAR_BUFFER_BUSY, errorInfo._errorCode );
    ASSERT_EQ( ERROR_NONE, mutexUnlock( &raw()->_accessMutex )._errorCode );
    EXPECT_EQ( 0U, size() );
    expectAllMutexesUnlocked();
}

TEST_F( CircularBufferTest, PushFromIsrIntoFullBufferWhileReadMutexHeldReturnsBusy )
{
    /* Only a push that fills the buffer takes the read mutex. */
    initDefault();
    pushRange( 1U, kCapacity );
    ASSERT_EQ( ERROR_NONE, mutexLock( &raw()->_readMutex, 0U )._errorCode );

    uint32_t value = 42U;
    IRQ_ENTER( 5U );
    sErrorCompact_t const errorInfo = circularBufferPush( &cb, &value, 1U );
    IRQ_EXIT();

    EXPECT_EQ( CIRCULAR_BUFFER_BUSY, errorInfo._errorCode );
    ASSERT_EQ( ERROR_NONE, mutexUnlock( &raw()->_readMutex )._errorCode );
    EXPECT_EQ( V( { 1U, 2U, 3U, 4U, 5U } ), popAll( kCapacity ) ) << "a busy push must not overwrite anything";
    expectAllMutexesUnlocked();
}

#else /* CIRCULAR_BUFFER_ISR_SKIPS_MUTEXES == DEF_TRUE */
/* ISR calls allowed, but the mutex driver won't let an ISR try-lock. */

TEST_F( CircularBufferTest, PushAndPopFromIsrSkipTheMutexes )
{
    initDefault();
    /* Held by "the thread" the ISR interrupted. In skip mode the ISR doesn't
       look at the mutexes at all -- the interrupts-off guard is what keeps
       it from landing mid-update on target. */
    ASSERT_EQ( ERROR_NONE, mutexLock( &raw()->_writeMutex, 0U )._errorCode );

    uint32_t value = 42U;
    uint32_t out = 0U;
    size_t copied = 0U;

    IRQ_ENTER( 5U );
    EXPECT_EQ( ERROR_NONE, circularBufferPush( &cb, &value, 1U )._errorCode );
    EXPECT_EQ( ERROR_NONE, circularBufferPop( &cb, &out, 1U, &copied )._errorCode );
    IRQ_EXIT();

    EXPECT_EQ( 1U, copied );
    EXPECT_EQ( 42U, out );

    bool locked = false;
    ASSERT_EQ( ERROR_NONE, mutexIsLocked( &raw()->_writeMutex, &locked )._errorCode );
    EXPECT_TRUE( locked ) << "the ISR must not have released a mutex it never took";
    ASSERT_EQ( ERROR_NONE, mutexUnlock( &raw()->_writeMutex )._errorCode );
    expectAllMutexesUnlocked();
}

#endif /* ISR mode */

#endif /* CIRCULAR_BUFFER_USE_MUTEX_DRIVER */
