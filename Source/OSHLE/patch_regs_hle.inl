#define TEST_DISABLE_REG_FUNCS DAEDALUS_PROFILE(__FUNCTION__);

// Called again from the same place: most likely a loop that waits for an interrupt. Let the time go by as fast as
// it did when every patch took 100 instructions, or games like Quake 64 turn such loops far more often.
static inline void ChargeWaitingLoop( u32 & last_ra )
{
	const u32 ra = gGPR[REG_ra]._u32_0;
	const s32 extra = ( 100 - kInterruptPairTime ) * COUNTER_INCREMENT_PER_OP;
	if( ra == last_ra && gCPUState.Events[ 0 ].mCount > 2 * extra )
	{
		gCPUState.CPUControl[C0_COUNT]._u32 += extra;
		gCPUState.Events[ 0 ].mCount -= extra;
	}
	last_ra = ra;
}

static u32 gLastDisableIntRA = 0;
static u32 gLastRestoreIntRA = 0;

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osDisableInt_Mario()
{
TEST_DISABLE_REG_FUNCS
	ChargeWaitingLoop( gLastDisableIntRA );
	u32 CurrSR = gCPUState.CPUControl[C0_SR]._u32;

	gCPUState.CPUControl[C0_SR]._u32 = CurrSR & ~SR_IE;
	gGPR[REG_v0]._s64 = (s64)(CurrSR & SR_IE);

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osDisableInt_Zelda()
{
TEST_DISABLE_REG_FUNCS
	// Same as the above
	ChargeWaitingLoop( gLastDisableIntRA );
	u32 CurrSR = gCPUState.CPUControl[C0_SR]._u32;

	gCPUState.CPUControl[C0_SR]._u32 = CurrSR & ~SR_IE;
	gGPR[REG_v0]._s64 = (s64)(CurrSR & SR_IE);

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
// This patch gives alot of speed!
u32 Patch___osRestoreInt()
{
TEST_DISABLE_REG_FUNCS
	ChargeWaitingLoop( gLastRestoreIntRA );
	gCPUState.CPUControl[C0_SR]._u32 |= gGPR[REG_a0]._u32_0;

	// Check if interrupts are pending, fixes Doom 64
	// ToDo, check if interrupts are enabled? ERL/EXL, or call R4300_SetSR?
	if (gCPUState.CPUControl[C0_SR]._u32 & gCPUState.CPUControl[C0_CAUSE]._u32 & CAUSE_IPMASK)
	{
		gCPUState.AddJob( CPU_CHECK_INTERRUPTS );
	}

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch_osGetCount()
{
TEST_DISABLE_REG_FUNCS

	gGPR[REG_v0]._s64 = (s64)gCPUState.CPUControl[C0_COUNT]._s32;

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osGetCause()
{
TEST_DISABLE_REG_FUNCS

	gGPR[REG_v0]._s64 = (s64)gCPUState.CPUControl[C0_CAUSE]._s32;

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osSetCompare()
{
TEST_DISABLE_REG_FUNCS

	CPU_SetCompare( gGPR[REG_a0]._u32_0 );

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osSetSR()
{
TEST_DISABLE_REG_FUNCS

	R4300_SetSR(gGPR[REG_a0]._u32_0);

	//DBGConsole_Msg(0, "__osSetSR()");

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osGetSR()
{
TEST_DISABLE_REG_FUNCS

	gGPR[REG_v0]._s64 = (s64)gCPUState.CPUControl[C0_SR]._s32;
	//DBGConsole_Msg(0, "__osGetSR()");

	return PATCH_RET_JR_RA;
}

//*****************************************************************************
//
//*****************************************************************************
u32 Patch___osSetFpcCsr()
{
TEST_DISABLE_REG_FUNCS
	gGPR[REG_v0]._s64 = (s64)gCPUState.FPUControl[31]._s32;

	gCPUState.FPUControl[31]._u32 = gGPR[REG_a0]._u32_0;
	#ifdef DAEDALUS_DEBUG_CONSOLE
	DBGConsole_Msg(0, "__osSetFpcCsr()");
#endif
	return PATCH_RET_JR_RA;
}
