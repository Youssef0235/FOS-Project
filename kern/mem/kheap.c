#include "kheap.h"
#include <inc/memlayout.h>
#include <inc/dynamic_allocator.h>
#include <kern/conc/sleeplock.h>
#include <kern/proc/user_environment.h>
#include <kern/mem/memory_manager.h>
#include "../conc/kspinlock.h"
#define sz (((uint32)KERNEL_HEAP_MAX - (uint32)KERNEL_HEAP_START) >> 12)
uint32 sizeAllocatedAt[sz] = {0};
uint32 physToVirt[sz] = {0};


//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//

//==============================================
// [1] INITIALIZE KERNEL HEAP:
//==============================================
//TODO: [PROJECT'25.GM#2] KERNEL HEAP - #0 kheap_init [GIVEN]
//Remember to initialize locks (if any)
void kheap_init()
{
	//==================================================================================
	//DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		initialize_dynamic_allocator(KERNEL_HEAP_START, KERNEL_HEAP_START + DYN_ALLOC_MAX_SIZE);
		set_kheap_strategy(KHP_PLACE_CUSTOMFIT);
		kheapPageAllocStart = dynAllocEnd + PAGE_SIZE;
		kheapPageAllocBreak = kheapPageAllocStart;
	}
	//==================================================================================
	//==================================================================================
	init_kspinlock(&klock, "KernelHeapLock");
}

//==============================================
// [2] GET A PAGE FROM THE KERNEL FOR DA:
//==============================================
int get_page(void* va)
{
	uint32 virtAddr = ROUNDDOWN((uint32)va, PAGE_SIZE);
	int ret = alloc_page(ptr_page_directory, virtAddr, PERM_WRITEABLE, 1);
	if (ret < 0)
	{
		panic("get_page() in kern: failed to allocate page from the kernel");
	}
	markVirtAddr(virtAddr);
	return ret;
}

//==============================================
// [3] RETURN A PAGE FROM THE DA TO KERNEL:
//==============================================
void return_page(void* va)
{
	uint32 virtAddr = ROUNDDOWN((uint32)va, PAGE_SIZE);
	unmarkVirtAddr(virtAddr);
	unmap_frame(ptr_page_directory, virtAddr);
}


bool isPageMapped(uint32 virtualAddress)
{
	int perms = pt_get_page_permissions(ptr_page_directory, virtualAddress);
	return (perms & PERM_PRESENT) || (perms & PERM_GUARDPAGE);
}

void* allocate(uint32 virtualAddress, uint32 numOfPages)
{
	virtualAddress = ROUNDDOWN(virtualAddress, PAGE_SIZE);
	for(int i = 0; i < numOfPages; i++)
	{
		uint32 currentVa = virtualAddress + (i << 12);
		get_page((void*)currentVa);
	}
	sizeAllocatedAt[(virtualAddress - kheapPageAllocStart) >> 12] = numOfPages;
	return (void*)virtualAddress;
}

void toFree(uint32 virtualAddress)
{
	virtualAddress = ROUNDDOWN(virtualAddress, PAGE_SIZE);
	uint32 numOfPages = sizeAllocatedAt[(virtualAddress - kheapPageAllocStart) >> 12];
	for(uint32 i = 0; i < numOfPages; i++)
	{
		uint32 currentPageVa = virtualAddress + (i << 12);
		return_page((void*)currentPageVa);
	}
	sizeAllocatedAt[(virtualAddress - kheapPageAllocStart) >> 12] = 0;
}

void markVirtAddr(uint32 virtualAddress)
{
	virtualAddress = ROUNDDOWN(virtualAddress, PAGE_SIZE);
	uint32* pageTable = NULL;
	struct FrameInfo* ptr = get_frame_info(ptr_page_directory, virtualAddress, &pageTable);
	if(ptr == NULL)
		return;
	int fNum = to_frame_number(ptr);
	physToVirt[fNum] = virtualAddress;
}

void unmarkVirtAddr(uint32 virtualAddress)
{
	virtualAddress = ROUNDDOWN(virtualAddress, PAGE_SIZE);
	uint32* pageTable = NULL;
	struct FrameInfo* ptr = get_frame_info(ptr_page_directory, virtualAddress, &pageTable);
	if(ptr == NULL)
		return;
	int fNum = to_frame_number(ptr);
	physToVirt[fNum] = 0;
}

//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//
//===================================
// [1] ALLOCATE SPACE IN KERNEL HEAP:
//===================================
void* kmalloc(unsigned int size)
{

	acquire_kspinlock(&klock);

	if (size <= DYN_ALLOC_MAX_BLOCK_SIZE)
	{
		void*va =  alloc_block(size);
		release_kspinlock(&klock);
		return va;
	}

	uint32 pagesNeeded = ROUNDUP(size, PAGE_SIZE) >> 12;
	uint32 wfCount = 0;
	uint32 wfStartVa = 0;

	for(uint32 i = kheapPageAllocStart; i < kheapPageAllocBreak; i += PAGE_SIZE)
	{
		uint32 currentVa = i;
		uint32 pagesFound = 0;

		while(currentVa < kheapPageAllocBreak && !isPageMapped(currentVa))
		{
			pagesFound++;
			currentVa += PAGE_SIZE;
		}

		if(pagesFound == pagesNeeded)
		{
			void*va = allocate(i, pagesNeeded);
			release_kspinlock(&klock);
			return va;
		}

		if(pagesFound > wfCount)
		{
			wfCount = pagesFound;
			wfStartVa = i;
		}

		if(currentVa >= kheapPageAllocBreak)
			break;

		i = currentVa;
	}


	if(wfCount >= pagesNeeded)
	{
		void*va = allocate(wfStartVa, pagesNeeded);
		release_kspinlock(&klock);
		return va;
	}

	uint32 oldBreakVa = kheapPageAllocBreak;

	uint32 kHeapMax = (uint32)KERNEL_HEAP_MAX;
	if(kheapPageAllocBreak > kHeapMax - (pagesNeeded << 12))
	{
		release_kspinlock(&klock);
		return NULL;
	}

	kheapPageAllocBreak += (pagesNeeded << 12);
	void*va = allocate(oldBreakVa, pagesNeeded);
	release_kspinlock(&klock);

	return va;
}


//=================================
// [2] FREE SPACE FROM KERNEL HEAP:
//=================================
void kfree(void* virtual_address)
{
	//TODO: [PROJECT'25.GM#2] KERNEL HEAP - #2 kfree
	//Your code is here

	acquire_kspinlock(&klock);

	uint32 va = (uint32)virtual_address;
	if(va >= dynAllocStart && va < dynAllocEnd)
	{
		free_block(virtual_address);
		release_kspinlock(&klock);
		return;
	}

	va = ROUNDDOWN(va, PAGE_SIZE);
	int numOfPages = sizeAllocatedAt[(va - kheapPageAllocStart) >> 12];

	if(numOfPages == 0)
		panic("Not Allocated Virtual Address");

	toFree(va);


	uint32 breakValue = kheapPageAllocBreak - PAGE_SIZE;

	while(kheapPageAllocBreak > kheapPageAllocStart && !isPageMapped(breakValue))
	{
		kheapPageAllocBreak = breakValue;
		breakValue -= PAGE_SIZE;
	}

	release_kspinlock(&klock);
	//Comment the following line
	//panic("kfree() is not implemented yet...!!");
}

//=================================
// [3] FIND VA OF GIVEN PA:
//=================================
unsigned int kheap_virtual_address(unsigned int physical_address)
{
	//TODO: [PROJECT'25.GM#2] KERNEL HEAP - #3 kheap_virtual_address
	//Your code is here
	int offset = EXTRACT_OFFSET(physical_address);
	struct FrameInfo*ptr = to_frame_info(physical_address);
	int fNum = to_frame_number(ptr);
	return (physToVirt[fNum] ? physToVirt[fNum] + offset : 0);
	//Comment the following line
	//panic("kheap_virtual_address() is not implemented yet...!!");
	/*EFFICIENT IMPLEMENTATION ~O(1) IS REQUIRED */
}

//=================================
// [4] FIND PA OF GIVEN VA:
//=================================
unsigned int kheap_physical_address(unsigned int virtual_address)
{
	//TODO: [PROJECT'25.GM#2] KERNEL HEAP - #4 kheap_physical_address
	//Your code is here
	uint32 *pageTable = NULL;
	get_page_table(ptr_page_directory, virtual_address, &pageTable);

	if (pageTable == NULL)
	    return 0;

	uint32 entry = pageTable[PTX(virtual_address)];

	if ((entry & PERM_PRESENT) == 0)
	    return 0;

	uint32 frameAddress = EXTRACT_ADDRESS(entry);
	uint32 offset = EXTRACT_OFFSET(virtual_address);
	return frameAddress + offset;
	//Comment the following line
	//panic("kheap_physical_address() is not implemented yet...!!");
	/*EFFICIENT IMPLEMENTATION ~O(1) IS REQUIRED */
}

//=================================================================================//
//============================== BONUS FUNCTION ===================================//
//=================================================================================//
// krealloc():

//	Attempts to resize the allocated space at "virtual_address" to "new_size" bytes,
//	possibly moving it in the heap.
//	If successful, returns the new virtual_address, in which case the old virtual_address must no longer be accessed.
//	On failure, returns a null pointer, and the old virtual_address remains valid.

//	A call with virtual_address = null is equivalent to kmalloc().
//	A call with new_size = zero is equivalent to kfree().

extern __inline__ uint32 get_block_size(void *va);

void *krealloc(void *virtual_address, uint32 new_size)
{
	//TODO: [PROJECT'25.BONUS#2] KERNEL REALLOC - krealloc
	//Your code is here
	//Comment the following line
	panic("krealloc() is not implemented yet...!!");
}
