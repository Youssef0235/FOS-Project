#include <inc/lib.h>
#define siz (((uint32)USER_HEAP_MAX - (uint32)USER_HEAP_START) >> 12)
uint32 sizeAllocatedAt[siz];
bool isAllocated[siz];
struct uspinlock uheapLock;

//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//

//==============================================
// [1] INITIALIZE USER HEAP:
//==============================================
int __firstTimeFlag = 1;
void uheap_init()
{
	if(__firstTimeFlag)
	{
		initialize_dynamic_allocator(USER_HEAP_START, USER_HEAP_START + DYN_ALLOC_MAX_SIZE);
		uheapPlaceStrategy = sys_get_uheap_strategy();
		uheapPageAllocStart = dynAllocEnd + PAGE_SIZE;
		uheapPageAllocBreak = uheapPageAllocStart;

		__firstTimeFlag = 0;
	}
	init_uspinlock(&uheapLock, "UserHeapLock", 1);
}

//==============================================
// [2] GET A PAGE FROM THE KERNEL FOR DA:
//==============================================
int get_page(void* va)
{
	uint32 virtAddr = ROUNDDOWN((uint32)va, PAGE_SIZE);
	int ret = __sys_allocate_page((void*)virtAddr, PERM_USER|PERM_WRITEABLE|PERM_UHPAGE);
	if (ret < 0)
	{
		panic("get_page() in user: failed to allocate page from the kernel");
	}
	markAsAllocated(virtAddr, 1);
	return 0;
}

//==============================================
// [3] RETURN A PAGE FROM THE DA TO KERNEL:
//==============================================
void return_page(void* va)
{
	uint32 virtAddr = ROUNDDOWN((uint32)va, PAGE_SIZE);
	int ret = __sys_unmap_frame(virtAddr);
	if (ret < 0)
	{
		panic("return_page() in user: failed to return a page to the kernel");
	}
	markAsFree(virtAddr);
}

//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//

//=================================
// [1] ALLOCATE SPACE IN USER HEAP:
//=================================
void* malloc(uint32 size)
{
	//==============================================================
	//DON'T CHANGE THIS CODE========================================
	uheap_init();
	if (size == 0) return NULL ;
	//==============================================================
	//TODO: [PROJECT'25.IM#2] USER HEAP - #1 malloc
	//Your code is here

	acquire_uspinlock(&uheapLock);

	if(size <= DYN_ALLOC_MAX_BLOCK_SIZE)
	{
		void*va = alloc_block(size);
		release_uspinlock(&uheapLock);
		return va;
	}

	uint32 pagesNeeded = ROUNDUP(size, PAGE_SIZE) >> 12;
	uint32 wfStartVa = 0;
	uint32 wfCount = 0;

	for(uint32 i = uheapPageAllocStart; i < uheapPageAllocBreak; i += PAGE_SIZE)
	{
		uint32 currentVa = i;
		uint32 pagesFound = 0;
		while(currentVa < uheapPageAllocBreak && !isAllocated[(currentVa - uheapPageAllocStart) >> 12])
		{
			pagesFound++;
			currentVa += PAGE_SIZE;
		}

		if(pagesFound == pagesNeeded)
		{
			sys_allocate_user_mem(i, size);
			markAsAllocated(i, pagesNeeded);
			release_uspinlock(&uheapLock);
			return (void*)i;
		}

		if(pagesFound > wfCount)
		{
			wfCount = pagesFound;
			wfStartVa = i;
		}

		if(currentVa >= uheapPageAllocBreak)
			break;

		i = currentVa;
	}

	if(wfCount >= pagesNeeded)
	{
		sys_allocate_user_mem(wfStartVa, size);
		markAsAllocated(wfStartVa, pagesNeeded);
		release_uspinlock(&uheapLock);
		return (void*)wfStartVa;
	}

	uint32 userHeapMax = (uint32)USER_HEAP_MAX;
	if(uheapPageAllocBreak > userHeapMax - (pagesNeeded << 12))
	{
		release_uspinlock(&uheapLock);
		return NULL;
	}

	uint32 returnAddress = uheapPageAllocBreak;
	uheapPageAllocBreak += (pagesNeeded << 12);

	sys_allocate_user_mem(returnAddress, size);
	markAsAllocated(returnAddress, pagesNeeded);

	release_uspinlock(&uheapLock);

	return (void*)returnAddress;

	//Comment the following line
	//panic("malloc() is not implemented yet...!!");
}

//=================================
// [2] FREE SPACE FROM USER HEAP:
//=================================
void free(void* virtual_address)
{
	//TODO: [PROJECT'25.IM#2] USER HEAP - #3 free
	//Your code is here

	acquire_uspinlock(&uheapLock);

	uint32 va = (uint32)virtual_address;
	if(va >= dynAllocStart && va < dynAllocEnd)
	{
		free_block(virtual_address);
		release_uspinlock(&uheapLock);
		return;
	}

	uint32 pagesAllocated = sizeAllocatedAt[(va - uheapPageAllocStart) >> 12];

	if(pagesAllocated == 0)
		panic("NOT ALLOCATED VIRTUAL ADDRESS");

	sys_free_user_mem(va, pagesAllocated << 12);
	markAsFree(va);

	uint32 breakValue = uheapPageAllocBreak - PAGE_SIZE;
	int idx = (breakValue - uheapPageAllocStart) >> 12;

	while(uheapPageAllocBreak > uheapPageAllocStart && !isAllocated[idx])
	{
		uheapPageAllocBreak -= PAGE_SIZE;
		idx--;
	}

	release_uspinlock(&uheapLock);

	//Comment the following line
	//panic("free() is not implemented yet...!!");
}

//=================================
// [3] ALLOCATE SHARED VARIABLE:
//=================================
void* smalloc(char *sharedVarName, uint32 size, uint8 isWritable)
{
	//==============================================================
	//DON'T CHANGE THIS CODE========================================
	uheap_init();
	if (size == 0) return NULL ;
	//==============================================================

	//TODO: [PROJECT'25.IM#3] SHARED MEMORY - #2 smalloc
	//Your code is here
	//Comment the following line
	panic("smalloc() is not implemented yet...!!");
}

//========================================
// [4] SHARE ON ALLOCATED SHARED VARIABLE:
//========================================
void* sget(int32 ownerEnvID, char *sharedVarName)
{
	//==============================================================
	//DON'T CHANGE THIS CODE========================================
	uheap_init();
	//==============================================================

	//TODO: [PROJECT'25.IM#3] SHARED MEMORY - #4 sget
	//Your code is here
	//Comment the following line
	panic("sget() is not implemented yet...!!");
}


//==================================================================================//
//============================== BONUS FUNCTIONS ===================================//
//==================================================================================//


//=================================
// REALLOC USER SPACE:
//=================================
//	Attempts to resize the allocated space at "virtual_address" to "new_size" bytes,
//	possibly moving it in the heap.
//	If successful, returns the new virtual_address, in which case the old virtual_address must no longer be accessed.
//	On failure, returns a null pointer, and the old virtual_address remains valid.

//	A call with virtual_address = null is equivalent to malloc().
//	A call with new_size = zero is equivalent to free().

//  Hint: you may need to use the sys_move_user_mem(...)
//		which switches to the kernel mode, calls move_user_mem(...)
//		in "kern/mem/chunk_operations.c", then switch back to the user mode here
//	the move_user_mem() function is empty, make sure to implement it.
void *realloc(void *virtual_address, uint32 new_size)
{
	//==============================================================
	//DON'T CHANGE THIS CODE========================================
	uheap_init();
	//==============================================================
	panic("realloc() is not implemented yet...!!");
}


//=================================
// FREE SHARED VARIABLE:
//=================================
//	This function frees the shared variable at the given virtual_address
//	To do this, we need to switch to the kernel, free the pages AND "EMPTY" PAGE TABLES
//	from main memory then switch back to the user again.
//
//	use sys_delete_shared_object(...); which switches to the kernel mode,
//	calls delete_shared_object(...) in "shared_memory_manager.c", then switch back to the user mode here
//	the delete_shared_object() function is empty, make sure to implement it.
void sfree(void* virtual_address)
{
	//TODO: [PROJECT'25.BONUS#5] EXIT #2 - sfree
	//Your code is here
	//Comment the following line
	panic("sfree() is not implemented yet...!!");

	//	1) you should find the ID of the shared variable at the given address
	//	2) you need to call sys_freeSharedObject()
}

void markAsAllocated(uint32 startVa, uint32 pagesNeeded)
{
	for(int i = 0; i < pagesNeeded; i++)
	{
		uint32 currentVa = startVa + (i << 12);
		int idx = (currentVa - uheapPageAllocStart) >> 12;
		isAllocated[idx] = 1;
	}
	sizeAllocatedAt[(startVa - uheapPageAllocStart) >> 12] = pagesNeeded;
}

void markAsFree(uint32 startVa)
{
	uint32 pages = sizeAllocatedAt[(startVa - uheapPageAllocStart) >> 12];
	for(int i = 0; i < pages; i++)
	{
		uint32 currentVa = startVa + (i << 12);
		int idx = (currentVa - uheapPageAllocStart) >> 12;
		isAllocated[idx] = 0;
	}
	sizeAllocatedAt[(startVa - uheapPageAllocStart) >> 12] = 0;
}

//==================================================================================//
//========================== MODIFICATION FUNCTIONS ================================//
//==================================================================================//
