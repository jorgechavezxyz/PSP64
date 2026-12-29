#ifndef MATH_MATH_H_
#define MATH_MATH_H_

#include <math.h>
#include <utility>


#ifdef DAEDALUS_PSP
#include <pspfpu.h>
// VFPU Math :D
//
// Todo : Move to SysPSP ?
//
// Note : Matrix math => check Matrix4x4.cpp
//

/* Cycles

- sinf(v) = 0.389418, cycles: 856
- vfpu_sinf(v) = 0.389418, cycles: 160

- cosf(v) = 0.921061, cycles: 990
- vfpu_cosf(v) = 0.921061, cycles: 154

- acosf(v) = 1.159279, cycles: 1433
- vfpu_acosf(v) = 1.159280, cycles: 107

- coshf(v) = 1.081072, cycles: 1885
- vfpu_coshf(v) = 1.081072, cycles: 246

- powf(v, v) = 0.693145, cycles: 3488
- vfpu_powf(v, v) = 0.693145, cycles: 412

- fabsf(v) = 0.400000, cycles: 7
- vfpu_fabsf(v) = 0.400000, cycles: 93	<== Slower on VFPU !

- sqrtf(v) = 0.632456, cycles: 40
- vfpu_sqrtf(v) = 0.632455, cycles: 240	<== Slower on VFPU !

*/

//Sign of Z coord from cross product normal, used for triangle front/back face culling //Corn
//Note that we pass s32 even if it is a f32! The check for <= 0.0f is valid also with signed integers(bit31 in f32 is sign bit)
//(((Bx - Ax)*(Cy - Ay) - (Cx - Ax)*(By - Ay)) * Aw * Bw * C.w) (BaseRenderer.h)
inline s32 vfpu_TriNormSign(u8 *Base, u32 v0, u32 v1, u32 v2) {
    u8* A= Base + (v0<<6);	//Base + v0 * sizeof( DaedalusVtx4 )
    u8* B= Base + (v1<<6);	//Base + v1 * sizeof( DaedalusVtx4 )
    u8* C= Base + (v2<<6);	//Base + v2 * sizeof( DaedalusVtx4 )
	s32 result;

    __asm__ volatile (
		"lv.q	R000, 16+%1\n"				//load projected V0 (A)
		"lv.q	R001, 16+%2\n"				//load projected V1 (B)
		"lv.q	R002, 16+%3\n"				//load projected V2 (C)
		"vcrs.t	R003, C030, C030\n"			//R003 = BCw, ACw, ABw
		"vscl.p	R000, R000, S003\n"			//scale Ax and Ay with BCw to avoid divide with Aw
		"vscl.p	R001, R001, S013\n"			//scale Bx and By with ACw to avoid divide with Bw
		"vscl.p	R002, R002, S023\n"			//scale Cx and Cy with ABw to avoid divide with Cw
		"vsub.p	R100, R000, R001\n"			//Make 2D vector with A-B
		"vsub.p R101, R001, R002\n"			//Make 2D vector with B-C
		"vdet.p S102, R100, R101\n"			//Calc 2x2 determinant with the two 2D vectors
        "vmul.s	S003, S003, S030\n"			//create ABCw (BCw * Aw)
        "vmul.s	S102, S102, S003\n"			//determinant * ABCw
		"mfv	%0, S102\n"					//Sign determins FRONT or BACK face triangle(Note we pass a float as s32 here since -0+ check works regardless!)
        : "=r"(result) :"m"(*A), "m"(*B), "m"(*C) );
    return result;
}


// out = a * b, 4x4 column-major (as glm). All three 16-byte aligned; out may be a or b.
inline void vfpu_MtxMul(float *out, const float *a, const float *b) {
	__asm__ volatile (
		"lv.q	C000,  0(%1)\n"
		"lv.q	C010, 16(%1)\n"
		"lv.q	C020, 32(%1)\n"
		"lv.q	C030, 48(%1)\n"
		"lv.q	C100,  0(%2)\n"
		"lv.q	C110, 16(%2)\n"
		"lv.q	C120, 32(%2)\n"
		"lv.q	C130, 48(%2)\n"
		"vmmul.q	M200, M000, M100\n"
		"sv.q	C200,  0(%0)\n"
		"sv.q	C210, 16(%0)\n"
		"sv.q	C220, 32(%0)\n"
		"sv.q	C230, 48(%0)\n"
	: : "r"(out), "r"(a), "r"(b) : "memory" );
}


// N64 matrix (16 high halves, then 16 low halves, halfwords swapped in each word) to floats.
// out 16-byte aligned, in word aligned: the N64 only guarantees 8 bytes, so no lv.q, and
// ulv.q corrupts FPU registers on a PSP-1000.
inline void vfpu_MtxFromN64(float *out, const void *in) {
	__asm__ volatile (
		"lv.s	S000,  0(%1)\n"				//C000 = high halves of rows 0 and 1
		"lv.s	S001,  4(%1)\n"
		"lv.s	S002,  8(%1)\n"
		"lv.s	S003, 12(%1)\n"
		"lv.s	S010, 16(%1)\n"				//C010 = high halves of rows 2 and 3
		"lv.s	S011, 20(%1)\n"
		"lv.s	S012, 24(%1)\n"
		"lv.s	S013, 28(%1)\n"
		"lv.s	S020, 32(%1)\n"				//C020 = low halves of rows 0 and 1
		"lv.s	S021, 36(%1)\n"
		"lv.s	S022, 40(%1)\n"
		"lv.s	S023, 44(%1)\n"
		"lv.s	S030, 48(%1)\n"				//C030 = low halves of rows 2 and 3
		"lv.s	S031, 52(%1)\n"
		"lv.s	S032, 56(%1)\n"
		"lv.s	S033, 60(%1)\n"
		"vs2i.p	C100, C000\n"				//signed, << 16
		"vs2i.p	C110, C002\n"
		"vs2i.p	C120, C010\n"
		"vs2i.p	C130, C012\n"
		"vus2i.p	C200, C020\n"				//unsigned, << 15
		"vus2i.p	C210, C022\n"
		"vus2i.p	C220, C030\n"
		"vus2i.p	C230, C032\n"
		"vi2f.q	C100, C100, 16\n"
		"vi2f.q	C110, C110, 16\n"
		"vi2f.q	C120, C120, 16\n"
		"vi2f.q	C130, C130, 16\n"
		"vi2f.q	C200, C200, 31\n"
		"vi2f.q	C210, C210, 31\n"
		"vi2f.q	C220, C220, 31\n"
		"vi2f.q	C230, C230, 31\n"
		"vadd.q	C100, C100[y,x,w,z], C200[y,x,w,z]\n"
		"vadd.q	C110, C110[y,x,w,z], C210[y,x,w,z]\n"
		"vadd.q	C120, C120[y,x,w,z], C220[y,x,w,z]\n"
		"vadd.q	C130, C130[y,x,w,z], C230[y,x,w,z]\n"
		"sv.q	C100,  0(%0)\n"
		"sv.q	C110, 16(%0)\n"
		"sv.q	C120, 32(%0)\n"
		"sv.q	C130, 48(%0)\n"
	: : "r"(out), "r"(in) : "memory" );
}


//Do SIN/COS in one go on VFPU //Corn
inline void vfpu_sincos(float r, float *s, float *c) {
	__asm__ volatile (
		"mtv      %2, S002\n"
		"vcst.s   S003, VFPU_2_PI\n"
		"vmul.s   S002, S002, S003\n"
		"vrot.p   C000, S002, [s, c]\n"
		"mfv      %0, S000\n"
		"mfv      %1, S001\n"
	: "=r"(*s), "=r"(*c): "r"(r));
}


//VFPU 3D Normalize vector //Corn (Vector3.h / Patch_gu_hle.inl)
inline void vfpu_norm_3Dvec(float *x, float *y, float *z)
{
   __asm__ volatile (
       "mtv   %0, S000\n"
       "mtv   %1, S001\n"
       "mtv   %2, S002\n"
       "vdot.t S010, C000, C000\n"
       "vrsq.s S010, S010\n"
       "vscl.t C000, C000, S010\n"
       "mfv   %0, S000\n"
       "mfv   %1, S001\n"
       "mfv   %2, S002\n"
       : "+r"(*x), "+r"(*y), "+r"(*z));
}


inline float vfpu_invSqrt(float x)	//Trick using int/float to get 1/SQRT() fast on FPU/CPU //Corn (Vector4.h)
{
 	union
		{
		int itg;
		float flt;
		} c;
	c.flt = x;
	c.itg = 0x5f375a86 - (c.itg >> 1);
	return 0.5f * c.flt *(3.0f - x * c.flt * c.flt );
}


//*****************************************************************************
//FPU Math :D
//*****************************************************************************
/*
sqrtf and fabsf are alot slower on the vfpuv, so let's do em on the fpu.
Check above notes for cycles/comparison
*/

#undef sqrtf
#undef roundf
#undef sinf
#undef cosf
#undef fabsf
#undef sincosf

// We map these because the compiler doesn't use the fpu math... we have to do it manually
//
#define isnanf(x)		pspFpuIsNaN((x))
#define sqrtf(x)		pspFpuSqrt((x))
#define roundf(x)		pspFpuRound((x))		// FIXME(strmnnrmn): results in an int! Alternate version below results in a float!
#define fabsf(x)		pspFpuAbs((x))
#define sinf(x)			pspFpuSin((x))
#define cosf(x)			pspFpuCos((x))
#define sincosf(x,s,c)	vfpu_sincos(x, s, c)

// #elif defined(DAEDALUS_POSIX) // XXX Compare with PSP fpu math // Does not work with Linux.
// #include <cmath>
// #define isnanf(x)		std::isnan((float x))
// #define sqrtf(x)		std::sqrtf((x))
// #define roundf(x)		std::roundf((x))		// FIXME(strmnnrmn): results in an int! Alternate version below results in a float!
// #define fabsf(x)		std::fabsf((x))
// #define sinf(x)			std::sinf((x))
// #define cosf(x)			std::cosf((x))
// #define sincosf(x,s,c)	std::sincosf(x, s, c)

#endif // DAEDALUS_PSP

 
#endif // MATH_MATH_H_
