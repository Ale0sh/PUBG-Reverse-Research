#pragma once
#define _USE_MATH_DEFINES
#include <math.h>
#include <string.h>
#include <cstdint>
#include <cstddef>
#include <algorithm>

// 浮点常量定义 / Floating-point constants
#define PI 					(3.1415926535897932f)
#define SMALL_NUMBER		(1.e-8f)
#define KINDA_SMALL_NUMBER	(1.e-4f)
#define BIG_NUMBER			(3.4e+38f)
#define EULERS_NUMBER       (2.71828182845904523536f)
#define UE_GOLDEN_RATIO		(1.6180339887498948482045868343656381f)	// 黄金比例，与斐波那契数列相关 / Golden ratio, related to the Fibonacci sequence
#define FLOAT_NON_FRACTIONAL (8388608.f) // 不小于此值的单精度浮点数无小数部分 / Single-precision floats above this have no fractional part

// 取自 float.h / Taken from float.h
#define MAX_FLT 3.402823466e+38F

// 辅助常量 / Auxiliary constants
#define INV_PI			(0.31830988618f)
#define HALF_PI			(1.57079632679f)

// 常用平方根 / Common square roots
#define UE_SQRT_2		(1.4142135623730950488016887242097f)
#define UE_SQRT_3		(1.7320508075688772935274463415059f)
#define UE_INV_SQRT_2	(0.70710678118654752440084436210485f)
#define UE_INV_SQRT_3	(0.57735026918962576450914878050196f)
#define UE_HALF_SQRT_2	(0.70710678118654752440084436210485f)
#define UE_HALF_SQRT_3	(0.86602540378443864676372317075294f)


// 数值精度相关常量 / Numerical precision constants
#define DELTA			(0.00001f)

// 归一化向量长度阈值，避免点积溢出 / Normalized vector threshold to prevent dot-product overflow
#define FLOAT_NORMAL_THRESH				(0.0001f)

 // 数值精度相关常量 / Numerical precision constants
#define THRESH_POINT_ON_PLANE			(0.10f)		// 平面前后及内侧测试厚度 / Plane front, back and inside test thickness
#define THRESH_POINT_ON_SIDE			(0.20f)		// 多边形侧面内外测试厚度 / Polygon side-plane inside and outside test thickness
#define THRESH_POINTS_ARE_SAME			(0.00002f)	// 判定两点重合的距离阈值 / Distance threshold for two points being identical
#define THRESH_POINTS_ARE_NEAR			(0.015f)	// 判定两点接近的距离阈值 / Distance threshold for two points being near
#define THRESH_NORMALS_ARE_SAME			(0.00002f)	// 判定两个法线重合的阈值 / Threshold for two normals being identical
#define THRESH_UVS_ARE_SAME			    (0.0009765625f)// 判定两个 UV 相同的阈值 / Threshold for two UVs being identical
													// 阈值过大将导致 CSG 分类错误 / Too large a threshold causes incorrect CSG classification
#define THRESH_VECTORS_ARE_NEAR			(0.0004f)	// 判定两个向量接近的距离阈值 / Distance threshold for two vectors being near
													// 阈值过大将导致纹理坐标与光照问题 / Too large a threshold causes texture and lighting issues
#define THRESH_SPLIT_POLY_WITH_PLANE	(0.25f)		// 将多边形对半切开的平面阈值 / Threshold for a plane splitting a polygon in half
#define THRESH_SPLIT_POLY_PRECISELY		(0.01f)		// 将多边形精确对半切开的平面阈值 / Threshold for a plane exactly splitting a polygon
#define THRESH_ZERO_NORM_SQUARED		(0.0001f)	// 视为零的单位法线平方阈值 / Squared threshold for a unit normal considered zero
#define THRESH_NORMALS_ARE_PARALLEL		(0.999845f)	// 法线平行判定阈值，约为 cos(1°) / Parallel normals threshold, roughly cosine(1 degree)
#define THRESH_NORMALS_ARE_ORTHOGONAL	(0.017455f)	// 法线垂直判定阈值，约为 cos(89°) / Orthogonal normals threshold, roughly cosine(89 degrees)

#define THRESH_VECTOR_NORMALIZED		(0.01f)		// 归一化向量允许误差（基于平方长度） / Tolerance for a normalized vector, against squared magnitude
#define THRESH_QUAT_NORMALIZED			(0.01f)		// 归一化四元数允许误差（基于平方长度） / Tolerance for a normalized quaternion, against squared magnitude

static float ConvertToRadians(float Degrees) { return Degrees * (PI / 180.0f); }
static float ConvertToDegrees(float Radians) { return Radians * (180.0f / PI); }

static bool IsNearlyZero(float Value, float ErrorTolerance = 1.e-8f)
{
	return fabs(Value) <= ErrorTolerance;
}

template< class T, class U >
static T Lerp(const T& A, const T& B, const U& Alpha)
{
	return (T)(A + Alpha * (B - A));
}

static float BezierInterp(float P0, float P1, float P2, float P3, float Alpha)
{
	const float P01 = Lerp(P0, P1, Alpha);
	const float P12 = Lerp(P1, P2, Alpha);
	const float P23 = Lerp(P2, P3, Alpha);
	const float P012 = Lerp(P01, P12, Alpha);
	const float P123 = Lerp(P12, P23, Alpha);
	const float P0123 = Lerp(P012, P123, Alpha);

	return P0123;
}

static void BezierToPower(float A1, float B1, float C1, float D1,
	float* A2, float* B2, float* C2, float* D2)
{
	float A = B1 - A1;
	float B = C1 - B1;
	float C = D1 - C1;
	float D = B - A;
	*A2 = C - B - D;
	*B2 = 3.0f * D;
	*C2 = 3.0f * A;
	*D2 = A1;
}

static int SolveCubic(float Coeff[4], float Solution[3])
{
	auto cbrt = [](float x) -> double
	{
		return ((x) > 0.0 ? pow((x), 1.0 / 3.0) : ((x) < 0.0 ? -pow((double)-(x), 1.0 / 3.0) : 0.0));
	};
	int     NumSolutions = 0;

	// 三次方程标准式 / Normal form of the cubic equation

	float A = Coeff[2] / Coeff[3];
	float B = Coeff[1] / Coeff[3];
	float C = Coeff[0] / Coeff[3];

	// 代入 x = y - A/3 消去二次项 / Substitute x = y - A/3 to remove the quadratic term

	float SqOfA = A * A;
	float P = 1.0f / 3 * (-1.0f / 3 * SqOfA + B);
	float Q = 1.0f / 2 * (2.0f / 27 * A * SqOfA - 1.0f / 3 * A * B + C);

	// 使用卡尔达诺公式求解 / Solve with Cardano formula

	float CubeOfP = P * P * P;
	float D = Q * Q + CubeOfP;

	if (IsNearlyZero(D))
	{
		if (IsNearlyZero(Q)) // 三重根解 / One triple root solution
		{
			Solution[0] = 0;
			NumSolutions = 1;
		}
		else // 一个单根与一个二重根 / One simple root and one double root
		{
			float u = cbrtf(-Q);
			Solution[0] = 2 * u;
			Solution[1] = -u;
			NumSolutions = 2;
		}
	}
	else if (D < 0) // 不可约情形：三个实根 / Casus irreducibilis: three real solutions
	{
		float phi = 1.0f / 3 * acosf(-Q / sqrtf(-CubeOfP));
		float t = 2 * sqrtf(-P);

		Solution[0] = t * cosf(phi);
		Solution[1] = -t * cosf(phi + PI / 3);
		Solution[2] = -t * cosf(phi - PI / 3);
		NumSolutions = 3;
	}
	else // 一个实根 / One real solution
	{
		float sqrt_D = sqrtf(D);
		float u = cbrtf(sqrt_D - Q);
		float v = -cbrtf(sqrt_D + Q);

		Solution[0] = u + v;
		NumSolutions = 1;
	}

	// 回代得到原方程的根 / Resubstitute to obtain roots of the original equation

	float Sub = 1.0f / 3 * A;

	for (int i = 0; i < NumSolutions; ++i)
	{
		Solution[i] -= Sub;

	}
	return NumSolutions;
}

static float Select(float Comparand, float ValueGEZero, float ValueLTZero)
{
	return Comparand >= 0.0 ? ValueGEZero : ValueLTZero;
}

// 计算精确的平方根倒数 / Compute an accurate inverse square root
static float InvSqrt(float F)
{
	return 1.0f / sqrtf(F);
}

// 计算 4x4 矩阵逆矩阵并写入目标缓冲区 / Invert the 4x4 matrix and store result in the destination
static void VectorMatrixInverse(void* DstMatrix, const void* SrcMatrix)
{
	typedef float Float4x4[4][4];
	const Float4x4& M = *((const Float4x4*)SrcMatrix);
	Float4x4 Result;
	float Det[4];
	Float4x4 Tmp;

	Tmp[0][0] = M[2][2] * M[3][3] - M[2][3] * M[3][2];
	Tmp[0][1] = M[1][2] * M[3][3] - M[1][3] * M[3][2];
	Tmp[0][2] = M[1][2] * M[2][3] - M[1][3] * M[2][2];

	Tmp[1][0] = M[2][2] * M[3][3] - M[2][3] * M[3][2];
	Tmp[1][1] = M[0][2] * M[3][3] - M[0][3] * M[3][2];
	Tmp[1][2] = M[0][2] * M[2][3] - M[0][3] * M[2][2];

	Tmp[2][0] = M[1][2] * M[3][3] - M[1][3] * M[3][2];
	Tmp[2][1] = M[0][2] * M[3][3] - M[0][3] * M[3][2];
	Tmp[2][2] = M[0][2] * M[1][3] - M[0][3] * M[1][2];

	Tmp[3][0] = M[1][2] * M[2][3] - M[1][3] * M[2][2];
	Tmp[3][1] = M[0][2] * M[2][3] - M[0][3] * M[2][2];
	Tmp[3][2] = M[0][2] * M[1][3] - M[0][3] * M[1][2];

	Det[0] = M[1][1] * Tmp[0][0] - M[2][1] * Tmp[0][1] + M[3][1] * Tmp[0][2];
	Det[1] = M[0][1] * Tmp[1][0] - M[2][1] * Tmp[1][1] + M[3][1] * Tmp[1][2];
	Det[2] = M[0][1] * Tmp[2][0] - M[1][1] * Tmp[2][1] + M[3][1] * Tmp[2][2];
	Det[3] = M[0][1] * Tmp[3][0] - M[1][1] * Tmp[3][1] + M[2][1] * Tmp[3][2];

	float Determinant = M[0][0] * Det[0] - M[1][0] * Det[1] + M[2][0] * Det[2] - M[3][0] * Det[3];
	const float	RDet = 1.0f / Determinant;

	Result[0][0] = RDet * Det[0];
	Result[0][1] = -RDet * Det[1];
	Result[0][2] = RDet * Det[2];
	Result[0][3] = -RDet * Det[3];
	Result[1][0] = -RDet * (M[1][0] * Tmp[0][0] - M[2][0] * Tmp[0][1] + M[3][0] * Tmp[0][2]);
	Result[1][1] = RDet * (M[0][0] * Tmp[1][0] - M[2][0] * Tmp[1][1] + M[3][0] * Tmp[1][2]);
	Result[1][2] = -RDet * (M[0][0] * Tmp[2][0] - M[1][0] * Tmp[2][1] + M[3][0] * Tmp[2][2]);
	Result[1][3] = RDet * (M[0][0] * Tmp[3][0] - M[1][0] * Tmp[3][1] + M[2][0] * Tmp[3][2]);
	Result[2][0] = RDet * (
		M[1][0] * (M[2][1] * M[3][3] - M[2][3] * M[3][1]) -
		M[2][0] * (M[1][1] * M[3][3] - M[1][3] * M[3][1]) +
		M[3][0] * (M[1][1] * M[2][3] - M[1][3] * M[2][1])
		);
	Result[2][1] = -RDet * (
		M[0][0] * (M[2][1] * M[3][3] - M[2][3] * M[3][1]) -
		M[2][0] * (M[0][1] * M[3][3] - M[0][3] * M[3][1]) +
		M[3][0] * (M[0][1] * M[2][3] - M[0][3] * M[2][1])
		);
	Result[2][2] = RDet * (
		M[0][0] * (M[1][1] * M[3][3] - M[1][3] * M[3][1]) -
		M[1][0] * (M[0][1] * M[3][3] - M[0][3] * M[3][1]) +
		M[3][0] * (M[0][1] * M[1][3] - M[0][3] * M[1][1])
		);
	Result[2][3] = -RDet * (
		M[0][0] * (M[1][1] * M[2][3] - M[1][3] * M[2][1]) -
		M[1][0] * (M[0][1] * M[2][3] - M[0][3] * M[2][1]) +
		M[2][0] * (M[0][1] * M[1][3] - M[0][3] * M[1][1])
		);
	Result[3][0] = -RDet * (
		M[1][0] * (M[2][1] * M[3][2] - M[2][2] * M[3][1]) -
		M[2][0] * (M[1][1] * M[3][2] - M[1][2] * M[3][1]) +
		M[3][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1])
		);
	Result[3][1] = RDet * (
		M[0][0] * (M[2][1] * M[3][2] - M[2][2] * M[3][1]) -
		M[2][0] * (M[0][1] * M[3][2] - M[0][2] * M[3][1]) +
		M[3][0] * (M[0][1] * M[2][2] - M[0][2] * M[2][1])
		);
	Result[3][2] = -RDet * (
		M[0][0] * (M[1][1] * M[3][2] - M[1][2] * M[3][1]) -
		M[1][0] * (M[0][1] * M[3][2] - M[0][2] * M[3][1]) +
		M[3][0] * (M[0][1] * M[1][2] - M[0][2] * M[1][1])
		);
	Result[3][3] = RDet * (
		M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) -
		M[1][0] * (M[0][1] * M[2][2] - M[0][2] * M[2][1]) +
		M[2][0] * (M[0][1] * M[1][2] - M[0][2] * M[1][1])
		);

	memcpy(DstMatrix, &Result, 16 * sizeof(float));
}