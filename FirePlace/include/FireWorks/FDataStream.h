//---------------------------------------------------------------------------------------
//
//  *****************   FIRAXIS GAME ENGINE   ********************
//
//  FILE:		FDataStream.h
//
//  AUTHOR:		Mustafa Thamer	--  11/25/2003
//
//  PURPOSE:	Basic stream class.
//				Easily read and write data to those kinds of streams using the same baseclass interface.
//
//---------------------------------------------------------------------------------------
//  Copyright (c) 2006 Firaxis Games, Inc. All rights reserved.
//---------------------------------------------------------------------------------------

#ifndef		FDATASTREAM_H
#define		FDATASTREAM_H
#pragma		once

#include "FFastVector.h"
#include "FArray.h"
#include "FEndian.h"

class YouMustImplementASerializeOperatorForThisTypeError;

//
// Stream base class
//
class FDataStream
{
public:
	// Types:
	//------
	//typedef void (*CallbackFxnType)();	// register an optional CB fxn.  It will be called every time a read/write occurs

	// Constructors:
	//-------------
	FDataStream(void);

	// Destructors:
	//------------
	virtual	~FDataStream(void);

	// Operators:
	//----------
	template <typename T>
	FDataStream& operator<<(const T& kData);
	template <typename T>
	FDataStream& operator>>(T& kData);
	// Abstract:
	//---------
	virtual unsigned int ReadIt(unsigned int byteCount, void* buffer) = 0;
	virtual unsigned int WriteIt(unsigned int byteCount, const void* buffer) = 0;
	virtual void Skip(unsigned int deltaByteCount) = 0;
	virtual void Rewind() = 0;

	// Virtual:
	//--------
	virtual bool AtEnd() const = 0;
	virtual void FastFwd() = 0;
	virtual unsigned int GetBytesUsed() const;
	virtual unsigned int GetPosition() const;
	virtual void SetPosition(unsigned int position);
	virtual void Truncate();
	virtual void Flush();
	virtual unsigned int GetEOF() const;
	virtual unsigned int GetSizeLeft() const;
	virtual void CopyToMem(void* mem);
	virtual void RaiseException( std::exception& kException ) const;

	// Methods:
	//--------

	// Endianness
	void SetDesiredEndianNess(FEndian::EEndianness e) { m_eEndianness = e; }
	FEndian::EEndianness GetDesiredEndianNess() const { return m_eEndianness; }

	// Deprecate these
	unsigned int WriteString(const char* szName);
	unsigned int WriteString(const wchar* szName);
	char* ReadString();			// allocates and returns memory , be sure to delete it, or there will be a leak
	wchar* ReadWideString();		// allocates and returns memory, be sure to delete it or there will be a leak
	unsigned int ReadString(char* szName); // reads characters from stream, can't check szName for size, may overrun memory
	unsigned int ReadString(wchar* szName); // reads characters from stream, can't check szName for size, may overrun memory

protected:
	// only access through shift operators << and >>
	// Writing
	unsigned int WriteString(const std::string& szName);
	unsigned int WriteString(int count, const std::string values[]);
	unsigned int WriteString(const std::wstring& szName);
	unsigned int WriteString(int count, const std::wstring values[]);
	void Write(const YouMustImplementASerializeOperatorForThisTypeError & szName);
	void Write(const std::string& szName);
	void Write(int count, const std::string values[]);
	void Write(const std::wstring& szName);
	void Write(int count, const std::wstring values[]);

	/*template <typename T>
	void Write(const T& value);*/
	template <typename T>
	void Write(int count, const T values[]);

	void Write(const GUID &); // JAR : todo  -- GUID isn't portable and should probably be handled elsewhere
	void Write(const bool &);
	void Write(const unsigned char &);
	void Write(const char &);
	void Write(const INT32 &);
	void Write(const UINT32 &);
	void Write(const UINT64 &);
	void Write(const INT64 &);
#ifndef		_NDS
	// On DS, UINT32 is a define for u32 which is a define for "unsigned long"
	void Write(const unsigned long &);
#endif	//	_NDS
	void Write(const INT16 &);
	void Write(const UINT16 &);
	void Write(const WCHAR &);
	void Write(const float &);
	void Write(const double &);

	void Write(int, const INT32 values[]);
	void Write(int, const UINT32 values[]);
	void Write(int, const INT64 values[]);
	void Write(int, const UINT64 values[]);
#ifndef		_NDS
	// On DS, UINT32 is a define for u32 which is a define for "unsigned long"
	void Write(int, const unsigned long values[]);
#endif	//	_NDS
	void Write(int, const INT16 values[]);
	void Write(int, const UINT16 values[]);
	void Write(int, const WCHAR values[]);
	void Write(int, const float values[]);
	void Write(int, const double values[]);
	void Write(int, const GUID values[]);

		// Reading
	unsigned int ReadString(std::string& szName);
	unsigned int ReadString(int count, std::string values[]);
	unsigned int ReadString(std::wstring& szName);
	unsigned int ReadString(int count, std::wstring values[]);
	
	void Read(YouMustImplementASerializeOperatorForThisTypeError & szName);
	void Read(std::string& szName);
	void Read(int count, std::string values[]);
	void Read(std::wstring& szName);
	void Read(int count, std::wstring values[]);
	/*template <class T>
	void Read(T& value); */
	
	template <class T>
	void Read(int count, T values[]);
	
	void Read(GUID &);
	void Read(bool &);
	void Read(unsigned char &);
	void Read(char &);
	// specializations for plain old data types
	void Read(INT32 &);
	void Read(UINT32 &);
	void Read(UINT64 &);
	void Read(INT64 &);
#ifndef		_NDS
	// On DS, UINT32 is a define for u32 which is a define for "unsigned long"
	void Read(unsigned long &);
#endif	//	_NDS
	void Read(INT16 &);
	void Read(UINT16 &);
	void Read(WCHAR &);
	void Read(float &);
	void Read(double &);

	void Read(int, GUID values[]); 
	void Read(int, INT32 values[]);
	void Read(int, UINT32 values[]);
	void Read(int, INT64 values[]);
	void Read(int, UINT64 values[]);
#ifndef		_NDS
	// On DS, UINT32 is a define for u32 which is a define for "unsigned long"
	void Read(int, unsigned long values[]);
#endif	//	_NDS
	void Read(int, INT16 values[]);
	void Read(int, UINT16 values[]);
	void Read(int, WCHAR values[]);
	void Read(int, float values[]);
	void Read(int, double values[]);



protected:
	// Members:
	//--------
	bool m_bEnableCB;
	FEndian::EEndianness m_eEndianness;		// the desired endianness of data

	unsigned int m_uiBytesRead;
	unsigned int m_uiPosition;	
};

#if defined(VP64_MT_AI_C8)
// VP64_MT_AI_C8 (c5-64bit-patch ticket 5640, item G22 of the "VP64 Multithreaded AI" port; adapted from OberjarlMagnus's
// build v0.1.0-beta, MidnightSaveArrays): a run of plain integers is written into the save as one block, with the
// same bytes and the same writes reaching the target stream as one write per element. The block is taken only while
// a VP64SaveBlocks::Scope has made this stream the active one (VP64MtAiC8.h), only for element types whose
// FDataStream::Write is a single WriteIt of the element's own bytes (bool, float, double, WCHAR and enums are left
// to the element loop), and only when the stream wants the machine's byte order.
#include <string.h>
namespace VP64SaveBlocks
{
	bool CanWrite(FDataStream& stream, unsigned int width, size_t count);
	void Write(FDataStream& stream, const void* values, unsigned int width, size_t count);

	template<typename T> inline unsigned int Width(const T*) { return 0; }
	inline unsigned int Width(const char*) { return sizeof(char); }
	inline unsigned int Width(const unsigned char*) { return sizeof(unsigned char); }
	inline unsigned int Width(const INT16*) { return sizeof(INT16); }
	inline unsigned int Width(const UINT16*) { return sizeof(UINT16); }
	inline unsigned int Width(const INT32*) { return sizeof(INT32); }
	inline unsigned int Width(const UINT32*) { return sizeof(UINT32); }
	inline unsigned int Width(const unsigned long*) { return sizeof(unsigned long); }
	inline unsigned int Width(const INT64*) { return sizeof(INT64); }
	inline unsigned int Width(const UINT64*) { return sizeof(UINT64); }

	// ticket 5646 (the forward-port of c5-64bit-patch ticket 5038's SAVEBLK; own code): the buffer of the save section
	// a Scope has opened on this thread (VP64MtAiC8.h). While it is set, a plain value written to that stream goes into
	// the buffer in place when it fits whole; a value that does not fit takes the stock path, whose WriteIt flushes
	// first, so the target stream receives the same writes as without the key. One per thread, zero outside a Scope.
	struct Sink
	{
		FDataStream* pStream;	// the CvBufferedWriteStream of the open Scope, or NULL
		char* pBuffer;			// its buffer
		unsigned int* pUsed;	// its bytes in use
		unsigned int uiSize;	// its size
#if defined(VP64_MT_AI_C8_COUNT)
		long long llPuts;		// test build only: values appended in place, and their bytes
		long long llPutBytes;
#endif
	};
	inline Sink& SinkOfThread()
	{
		static thread_local Sink s_kSink;	// zero-initialised (static storage)
		return s_kSink;
	}

	// The types whose FDataStream::Write(const T&) is one WriteIt of sizeof(T) bytes of the value on a stream in the
	// machine's byte order (tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp); bool is written as 0 or 1.
	template<typename T> struct Plain { enum { value = 0 }; };
	template<> struct Plain<bool> { enum { value = 1 }; };
	template<> struct Plain<char> { enum { value = 1 }; };
	template<> struct Plain<unsigned char> { enum { value = 1 }; };
	template<> struct Plain<INT16> { enum { value = 1 }; };
	template<> struct Plain<UINT16> { enum { value = 1 }; };
	template<> struct Plain<INT32> { enum { value = 1 }; };
	template<> struct Plain<UINT32> { enum { value = 1 }; };
	template<> struct Plain<unsigned long> { enum { value = 1 }; };
	template<> struct Plain<INT64> { enum { value = 1 }; };
	template<> struct Plain<UINT64> { enum { value = 1 }; };
	template<> struct Plain<float> { enum { value = 1 }; };
	static_assert(sizeof(bool) == 1 && sizeof(INT16) == 2 && sizeof(INT32) == 4 && sizeof(unsigned long) == 4 &&
		sizeof(INT64) == 8 && sizeof(float) == 4, "VP64SaveBlocks::Plain assumes these sizes");

	template<typename T>
	inline bool PutBytes(Sink& k, const FDataStream* pStream, const T& value)
	{
		if (k.pStream != pStream)
			return false;
		const unsigned int n = *k.pUsed;
		if (n + sizeof(T) > k.uiSize)
			return false;
		memcpy(k.pBuffer + n, &value, sizeof(T));
		*k.pUsed = n + static_cast<unsigned int>(sizeof(T));
#if defined(VP64_MT_AI_C8_COUNT)
		k.llPuts++;
		k.llPutBytes += sizeof(T);
#endif
		return true;
	}

	template<typename T, bool bPlain = (Plain<T>::value != 0)>
	struct Putter
	{
		static inline bool PutIn(Sink&, const FDataStream*, const T&) { return false; }
	};
	template<typename T>
	struct Putter<T, true>
	{
		static inline bool PutIn(Sink& k, const FDataStream* pStream, const T& value) { return PutBytes(k, pStream, value); }
	};
	template<>
	struct Putter<bool, true>
	{
		static inline bool PutIn(Sink& k, const FDataStream* pStream, const bool& value)
		{
			const unsigned char c = value ? 1 : 0;
			return PutBytes(k, pStream, c);
		}
	};

	// FDataStream::operator<<: the value appended in place when this stream is the thread's open save section
	template<typename T>
	inline bool Put(const FDataStream* pStream, const T& value)
	{
		return Putter<T>::PutIn(SinkOfThread(), pStream, value);
	}

	template<typename T>
	inline bool TryWrite(FDataStream& stream, const T* values, size_t count)
	{
		const unsigned int width = Width(values);
		if (!width || !CanWrite(stream, width, count))
			return false;
		Write(stream, values, width, count);
		return true;
	}
}
#endif
#line 200
template<typename ValueType, size_t count>
FDataStream & operator<<(FDataStream & saveTo, const ValueType (&readFrom)[count])
{
#if defined(VP64_MT_AI_C8)
	if (VP64SaveBlocks::TryWrite(saveTo, readFrom, count))
		return saveTo;
#endif
#line 203
	size_t i = 0;
	for(i = 0; i < count; ++i)
	{
		saveTo << readFrom[i];
	}
	return saveTo;
}

template<typename ValueType, size_t count>
FDataStream & operator>>(FDataStream & loadFrom, ValueType (&writeTo)[count])
{
	size_t i = 0;
	for(i = 0; i < count; ++i)
	{
		loadFrom >> writeTo[i];
	}
	return loadFrom;
}

template < class T >
inline FDataStream& FDataStream::operator <<( const T& kData )
{
	// If the compiler produces an error here complaining about 
	// YouMustImplementASerializeOperatorForThisTypeError then
	// it could not find a specialization for the type supplied
	// in scope. If a specialization exists, be sure to include
	// the header (FStlContainerSerialization.h, for example), 
	// if not, implement :
	// FDataStream & operator<<(FDataStream &, YourCustomType &)
#if defined(VP64_MT_AI_C8)
	// ticket 5646 (SAVEBLK): a plain value on the thread's open save section goes into its buffer in place
	if (VP64SaveBlocks::Plain<T>::value && VP64SaveBlocks::Put(this, kData))
		return ( *this );
#endif
#line 232
	Write( kData );
	return ( *this );
}

template < class T >
inline FDataStream& FDataStream::operator >>( T& kData )
{
	// If the compiler produces an error here complaining about 
	// YouMustImplementASerializeOperatorForThisTypeError then
	// it could not find a specialization for the type supplied
	// in scope. If a specialization exists, be sure to include
	// the header (FStlContainerSerialization.h, for example), 
	// if not, implement :
	// FDataStream & operator>>(FDataStream &, YourCustomType &)
	Read( kData );
	return ( *this );
}

/* JAR  - disabling this catch-all. It takes any non-specialized
          type, gets sizeof(T), then dumps it through a void *
		  producing a raw memory dump of the type in the stream.
		  Disabling this uncovered dozens of probably unknown bugs 
		  in serialization.

                                    ________
                              , -‘”          ``~ ,
                          , -”                    “- ,
                        ,/                           ”:,
                     ,?                                 \,
                    /                                    ,}
                  /                               ,:`^`  }
                /                              ,:”       /
               ?    __                        :`        /
              /__ (   “~-,_                 ,:`        /
             /(_  ”~,_    “~,_             ,:`       _/
            {  _$;_  ”=,_    “-,_     ,-~-,}, ~”;/  }
             ((   *~_  ”=- _    “;,, /`  /”          /
     ,,,___ \`~,     “~ ,           `     }         /
              (  `=-,,   `                 (  ;_,,-”
              / `~,      `-                 \   /\
               \`~ *-,                       |, / \,__
  ,,_          } >- _\                      |         `=~-,
       `=~-,_\_      `\,                     \
                  `=~-,, \,                    \
                            `:,,                `\        __
                                `=-,            ,%`>--==``
                                   _\    _,-%       `\
                                 ,<`  _|_,-&``      `\

             P I C A R D    F A C E P A L M
Because expressing how dumb that was in words just doesn't work

template < class T >
inline void FDataStream::Write( const T& value )
{
	WriteIt( sizeof ( T ), &value );
}
template < class T >
inline void FDataStream::Read( T& value )
{
ReadIt( sizeof ( T ), &value );
}
*/
template < class T >
inline void FDataStream::Write( int count, const T values[] )
{
	if (sizeof(T) == 1)
		WriteIt( count, values );
	else
	{
#if defined(VP64_MT_AI_C8)
		if (count > 0 && VP64SaveBlocks::TryWrite(*this, values, static_cast<size_t>(count)))
			return;
#endif
#line 302
		int i;
		for(i=0;i<count;i++)
		{
			//Write( values[i] );
			*this << values[i];
		}
	}
}

template < class T >
inline void FDataStream::Read( int count, T values[] )
{
	if (sizeof(T) == 1)
		ReadIt( count, values );
	else
	{
		int i;
		for(i=0;i<count;i++)
		{
			// JAR  - comment this out, allow data stream to 
			// call user-supplied serialization, and not
			// restrict the class to the hard-coded types
			// available here
		//	Read( values[i] );
			*this >> values[i];
		}
	}
}

/*
template<typename T>
FDataStream & operator<<(FDataStream & saveTo, const T & readFrom)
{
	saveTo.Write(readFrom);
	return saveTo;
}

template<typename T>
FDataStream & operator>>(FDataStream & loadFrom, T & writeTo)
{
	loadFrom.Read(writeTo);
	return loadFrom;
}
*/

//-----------------------------------------------------------------------
// Support a bunch of legacy code that passes raw pointer data, arrays with magic number counts
// and dynamically allocated arrays. These should probably be encapsulated in containers
// for safety and manageability (std::vector, for example)
//-----------------------------------------------------------------------
template<typename ValueType>
class ArrayWrapper
{
public:
	ArrayWrapper(int count, ValueType * values)
		: m_values(values), m_count(count) {}

	ValueType * getArray()
	{
		return m_values;
	}
	const ValueType * getArray() const
	{
		return m_values;
	}

	int getCount() const
	{
		return m_count;
	}

	// Read an array, assuming there is a count value at the current position
	// in the stream.  If the count is less that the array size, the remaining entries
	// in the array will be filled with the supplied value.  If the count is greater than
	// the array, the remaining items in the stream will be skipped
	void readCounted(FDataStream & readFrom, ValueType tFill = (ValueType)0)
	{
		int i = 0;
		int iStreamCount;
		readFrom >> iStreamCount;
		int iArrayCount = getCount();
		int readCount = (iStreamCount < iArrayCount)?iStreamCount:iArrayCount;
		ValueType * values = getArray();
		for(i = 0; i < readCount; ++i)
		{
			readFrom >> values[i];
		}
		if (iStreamCount < iArrayCount)
		{
			for(; i < iArrayCount; ++i)
			{
				values[i] = tFill;
			}
		}
		else
		if (iStreamCount > iArrayCount)
		{
			for(; i < iStreamCount; ++i)
			{
				readFrom >> tFill;
			}		
		}
		
	}

	// Writes out the array, with a count value first.
	void writeCounted(FDataStream & writeTo)
	{
		int i = 0;
		int count = getCount();
		writeTo << count;
		const ValueType * values = getArray();
		for(i = 0; i < count; ++i)
		{
			writeTo << values[i];
		}
	}

private:
	// disabled, this wrapper does not belong in containers 
	// or allow copy construction
	ArrayWrapper();
	ArrayWrapper(const ArrayWrapper &);
	ArrayWrapper & operator=(const ArrayWrapper &);

	ValueType * m_values;
	int         m_count;
};

//Const version for writing (stores only a const pointer)
template< typename ValueType >
class ArrayWrapperConst
{
public:
	ArrayWrapperConst(int count, const ValueType * values)
		: m_values(values), m_count(count) {}

	const ValueType* getArray() const
	{
		return m_values;
	}
	int getCount() const
	{
		return m_count;
	}

	// Writes out the array, with a count value first.
	void writeCounted(FDataStream & writeTo)
	{
		int i = 0;
		int count = getCount();
		writeTo << count;
		const ValueType * values = getArray();
		for(i = 0; i < count; ++i)
		{
			writeTo << values[i];
		}
	}

private:

	// disabled, this wrapper does not belong in containers 
	// or allow copy construction
	ArrayWrapperConst();
	ArrayWrapperConst(const ArrayWrapperConst &);
	ArrayWrapperConst & operator=(const ArrayWrapperConst &);

	const ValueType * m_values;
	int         m_count;
};

//-----------------------------------------------------------------------
//-----------------------------------------------------------------------
// Stream operators for array wrapper classes
//-----------------------------------------------------------------------
//-----------------------------------------------------------------------

template<typename ValueType>
FDataStream & operator<<(FDataStream & saveTo, const ArrayWrapper<ValueType> & v)
{
	int i = 0;
	int count = v.getCount();
	const ValueType * values = v.getArray();
#if defined(VP64_MT_AI_C8)
	if (count > 0 && VP64SaveBlocks::TryWrite(saveTo, values, static_cast<size_t>(count)))
		return saveTo;
#endif
#line 485
	for(i = 0; i < count; ++i)
	{
		saveTo << values[i];
	}
	return saveTo;
}

template<typename ValueType>
FDataStream & operator>>(FDataStream & loadFrom, ArrayWrapper<ValueType> & v)
{
	int i = 0;
	int count = v.getCount();
	ValueType * values = v.getArray();
	for(i = 0; i < count; ++i)
	{
		loadFrom >> values[i];
	}
	return loadFrom;
}

template<typename ValueType>
FDataStream & operator<<(FDataStream & saveTo, const ArrayWrapperConst<ValueType> & v)
{
	int i = 0;
	int count = v.getCount();
	const ValueType * values = v.getArray();
#if defined(VP64_MT_AI_C8)
	if (count > 0 && VP64SaveBlocks::TryWrite(saveTo, values, static_cast<size_t>(count)))
		return saveTo;
#endif
#line 511
	for(i = 0; i < count; ++i)
	{
		saveTo << values[i];
	}
	return saveTo;
}

template<typename ValueType>
FDataStream & operator>>(FDataStream & loadFrom, ArrayWrapperConst<ValueType> & v)
{
	int i = 0;
	int count = v.getCount();
	ValueType * values = v.getArray();
	for(i = 0; i < count; ++i)
	{
		loadFrom >> values[i];
	}
	return loadFrom;
}


//-----------------------------------------------------------------------
//-----------------------------------------------------------------------
//Serialization for Firaxis::Array
//-----------------------------------------------------------------------
//-----------------------------------------------------------------------
template< class T, unsigned int ARRAY_SIZE >
FDataStream & operator >> ( FDataStream & kStream, Firaxis::Array<T, ARRAY_SIZE> & kArray )
{
	for( unsigned int i = 0; i < kArray.size(); ++i )
	{
		kStream >> kArray[i];
	}
	return kStream;
}

template< class T, unsigned int ARRAY_SIZE >
FDataStream & operator << (FDataStream & kStream, const Firaxis::Array< T, ARRAY_SIZE > & kArray )
{
#if defined(VP64_MT_AI_C8)
	if (kArray.size() > 1 && VP64SaveBlocks::TryWrite(kStream, &kArray[0], kArray.size()))
		return kStream;
#endif
#line 550
	for( unsigned int i = 0; i < kArray.size(); ++i )
	{
		kStream << kArray[i];
	}
	return kStream;
}


//-----------------------------------------------------------------------
//-----------------------------------------------------------------------
//Serialization for FFastVector and FStaticVector
//-----------------------------------------------------------------------
//-----------------------------------------------------------------------
template< class T, bool bPODType, unsigned int AllocPool, unsigned int nSubID >
FDataStream & operator >> ( FDataStream & kStream, FFastVector< T, bPODType, AllocPool, nSubID > & kVec )
{
	unsigned int iSize;
	kStream >> iSize;

	if(iSize > kVec.size())
	{
		unsigned int count = iSize - kVec.size();
		kVec.push_back_copy(T(), count);
	}
	
	unsigned int i = 0;
	for( i = 0; i < iSize; ++i )
	{
		kStream >> kVec[i];
	}
	return kStream;
}

template< class T, bool bPODType, unsigned int AllocPool, unsigned int nSubID >
FDataStream & operator << ( FDataStream & kStream, const FFastVector< T, bPODType, AllocPool, nSubID > & kVec )
{
	kStream << kVec.size();
	for( unsigned int i = 0; i < kVec.size(); ++i )
	{
		kStream << kVec[i];
	}
	return kStream;
}

template< class T, unsigned int L, bool bPODType, unsigned int AllocPool, unsigned int nSubID >
FDataStream & operator >> ( FDataStream & kStream, FStaticVector< T, L, bPODType, AllocPool, nSubID > & kVec )
{
	unsigned int iSize;
	kStream >> iSize;
	kVec.resize( iSize );

	for( unsigned int i = 0; i < iSize; ++i )
	{
		kStream >> kVec[i];
	}
	return kStream;
}

template< class T, unsigned int L, bool bPODType, unsigned int AllocPool, unsigned int nSubID >
FDataStream & operator << ( FDataStream & kStream, const FStaticVector< T, L, bPODType, AllocPool, nSubID > & kVec )
{
	kStream << (unsigned int)kVec.size();

	for( unsigned int i = 0; i < kVec.size(); ++i )
	{
		kStream << kVec[i];
	}
	return kStream;
}

#endif	//FDATASTREAM_H

