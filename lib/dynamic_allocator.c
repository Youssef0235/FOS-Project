/*
 * dynamic_allocator.c
 *
 *  Created on: Sep 21, 2023
 *      Author: HP
 */
#include <inc/assert.h>
#include <inc/string.h>
#include "../inc/dynamic_allocator.h"

//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//
//==================================
//==================================
// [1] GET PAGE VA:
//==================================
__inline__ uint32 to_page_va(struct PageInfoElement *ptrPageInfo)
{
	if (ptrPageInfo < &pageBlockInfoArr[0] || ptrPageInfo >= &pageBlockInfoArr[DYN_ALLOC_MAX_SIZE/PAGE_SIZE])
			panic("to_page_va called with invalid pageInfoPtr");
	//Get start VA of the page from the corresponding Page Info pointer
	int idxInPageInfoArr = (ptrPageInfo - pageBlockInfoArr);
	return dynAllocStart + (idxInPageInfoArr << PGSHIFT);
}

//==================================
// [2] GET PAGE INFO OF PAGE VA:
//==================================
__inline__ struct PageInfoElement * to_page_info(uint32 va)
{
	int idxInPageInfoArr = (va - dynAllocStart) >> PGSHIFT;
	if (idxInPageInfoArr < 0 || idxInPageInfoArr >= DYN_ALLOC_MAX_SIZE/PAGE_SIZE)
		panic("to_page_info called with invalid pa");
	return &pageBlockInfoArr[idxInPageInfoArr];
}

//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//

//==================================
// [1] INITIALIZE DYNAMIC ALLOCATOR:
//==================================
bool is_initialized = 0;
void initialize_dynamic_allocator(uint32 daStart, uint32 daEnd)
{
	//==================================================================================
	//DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		assert(daEnd <= daStart + DYN_ALLOC_MAX_SIZE);
		is_initialized = 1;
	}
	//==================================================================================
	//==================================================================================
	//TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #1 initialize_dynamic_allocator
	//Your code is here
	dynAllocStart = daStart;
	dynAllocEnd = daEnd;
	LIST_INIT(&freePagesList);

	uint32 arrSize = (dynAllocEnd - dynAllocStart) >> 12;
	for(uint32 i = 0; i < arrSize; i++)
	{
		pageBlockInfoArr[i].block_size = 0;
		pageBlockInfoArr[i].num_of_free_blocks = 0;
		LIST_INSERT_TAIL(&freePagesList, &pageBlockInfoArr[i]);
	}
	arrSize = LOG2_MAX_SIZE - LOG2_MIN_SIZE + 1;
	for(int i = 0; i < arrSize; i++)
		LIST_INIT(&freeBlockLists[i]);
	//Comment the following line
	// panic("initialize_dynamic_allocator() Not implemented yet");

}

//===========================
// [2] GET BLOCK SIZE:
//===========================
__inline__ uint32 get_block_size(void *va)
{
	//TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #2 get_block_size
	//Your code is here
	uint32 virtualAddress = (uint32)va;
	int pageIdx = (virtualAddress - dynAllocStart) >> 12;
	return pageBlockInfoArr[pageIdx].block_size;
	//Comment the following line
	//panic("get_block_size() Not implemented yet");
}

//===========================
// 3) ALLOCATE BLOCK:
//===========================
void *alloc_block(uint32 size)
{
    assert(size <= DYN_ALLOC_MAX_BLOCK_SIZE);

    if (size == 0)
        return NULL;

    uint32 nearestPower = 8, idxOfPower = 0;

    while (nearestPower < size)
    {
        nearestPower <<= 1;
        idxOfPower++;
    }

    if(!LIST_EMPTY(&freeBlockLists[idxOfPower]))
     {
        struct BlockElement* freeBlock = LIST_FIRST(&freeBlockLists[idxOfPower]);
        LIST_REMOVE(&freeBlockLists[idxOfPower], freeBlock);

        uint32 blockVA = (uint32)freeBlock;
        uint32 pageIdx = (blockVA - dynAllocStart) >> 12;
        pageBlockInfoArr[pageIdx].num_of_free_blocks--;
        return (void*)freeBlock;
      }

    if (!LIST_EMPTY(&freePagesList))
    {
        struct PageInfoElement* freePage = LIST_FIRST(&freePagesList);
        LIST_REMOVE(&freePagesList, freePage);

        uint32 pageVA = to_page_va(freePage);
        get_page((void*)pageVA);

        int shift = idxOfPower + 3;
        int totalBlocks = PAGE_SIZE >> shift;
        for (int i = 1; i < totalBlocks; i++)
        {
            struct BlockElement* currentBlock = (struct BlockElement*)(pageVA + (i << shift));
            LIST_INSERT_TAIL(&freeBlockLists[idxOfPower], currentBlock);
        }

        uint32 pageIdx = (pageVA - dynAllocStart) >> 12;
        pageBlockInfoArr[pageIdx].num_of_free_blocks = totalBlocks - 1;
        pageBlockInfoArr[pageIdx].block_size = nearestPower;

        struct BlockElement* freeBlock = (struct BlockElement*)pageVA;
        return (void*)freeBlock;
    }

    int _size = LOG2_MAX_SIZE - LOG2_MIN_SIZE + 1;

    for(int i = idxOfPower + 1; i < _size; i++)
    {
    	if(!LIST_EMPTY(&freeBlockLists[i]))
    	{
    		struct BlockElement* freeBlock = LIST_FIRST(&freeBlockLists[i]);
    		LIST_REMOVE(&freeBlockLists[i], freeBlock);

    		uint32 blockVA = (uint32)freeBlock;
    		uint32 pageIdx = (blockVA - dynAllocStart) >> 12;
    		pageBlockInfoArr[pageIdx].num_of_free_blocks--;
    		return (void*)freeBlock;
    	}

    }
    // Case 4: Panic
    panic("Cannot Allocate, 4th Case");
    //Comment the following line
    //panic("alloc_block() Not implemented yet");
    //TODO: [PROJECT'25.BONUS#1] DYNAMIC ALLOCATOR - block if no free block
}


//===========================
// [4] FREE BLOCK:
//===========================
void free_block(void *va)
{
	//==================================================================================
	//DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		assert((uint32)va >= dynAllocStart && (uint32)va < dynAllocEnd);
	}
	//==================================================================================
	//==================================================================================

	//TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #4 free_block
	//Your code is here

	uint32 sizeOfBlock = get_block_size(va);
	uint32 blockVA = (uint32)va;
	uint32 idxOfPage = (blockVA - dynAllocStart) >> 12;

	pageBlockInfoArr[idxOfPage].num_of_free_blocks++;

	// Get Idx Of Size In freeBlockLists
	int idxOfPower = 0, temp = sizeOfBlock;
	while(temp > 8)
	{
		idxOfPower++;
		temp >>= 1;
	}

	struct BlockElement* block = (struct BlockElement*)va;
	LIST_INSERT_TAIL(&freeBlockLists[idxOfPower], block);

	int shift = idxOfPower + 3;
	int totalBlocks = PAGE_SIZE >> shift;
	if(pageBlockInfoArr[idxOfPage].num_of_free_blocks == totalBlocks)
	{
		pageBlockInfoArr[idxOfPage].num_of_free_blocks = 0;
		pageBlockInfoArr[idxOfPage].block_size = 0;

		uint32 pageVA = ROUNDDOWN(blockVA, PAGE_SIZE);

		struct PageInfoElement* pageInfo = to_page_info(pageVA);

	    for (int i = 0; i < totalBlocks; i++)
	    {
	       struct BlockElement* currentBlock = (struct BlockElement*)(pageVA + (i << shift));
	       LIST_REMOVE(&freeBlockLists[idxOfPower], currentBlock);
	    }

	    LIST_INSERT_TAIL(&freePagesList, pageInfo);

	    return_page((void*)pageVA);
	}


	//Comment the following line
	//panic("free_block() Not implemented yet");
}

//==================================================================================//
//============================== BONUS FUNCTIONS ===================================//
//==================================================================================//

//===========================
// [1] REALLOCATE BLOCK:
//===========================
void *realloc_block(void* va, uint32 new_size)
{
	//TODO: [PROJECT'25.BONUS#2] KERNEL REALLOC - realloc_block
	//Your code is here
	//Comment the following line
	panic("realloc_block() Not implemented yet");
}
