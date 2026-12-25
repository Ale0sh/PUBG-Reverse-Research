#include "quat.h"
#include "vector.h"
#include "matrix.h"

FVector FQuat::RotateVector(const FVector& V) const
{
	// 四元数旋转向量公式及其展开形式 / Quaternion vector rotation formula and expansion

	const FVector Q(X, Y, Z);
	const FVector T = (Q ^ V) * 2.0;
	const FVector Result = V + (T * W) + (Q ^ T);
	return Result;
}

FVector FQuat::operator*(const FVector& V) const { return RotateVector(V); }

FQuat::FQuat(const FMatrix& M) {
	// 缩放轴接近零时返回单位四元数，零缩放丢失旋转 / Identity quaternion when axes near zero; zero scale loses rotation
	if (M.GetScaledAxisX().IsNearlyZero() || M.GetScaledAxisY().IsNearlyZero() || M.GetScaledAxisZ().IsNearlyZero())
	{
		*this = FQuat();
		return;
	}

	float s;

	// 检查矩阵对角线（迹） / Check the matrix diagonal trace
	const float tr = M.M[0][0] + M.M[1][1] + M.M[2][2];

	if (tr > 0)
	{
		float InvS = InvSqrt(tr + 1.f);
		this->W = 0.5f * (1.f / InvS);
		s = 0.5f * InvS;

		this->X = (M.M[1][2] - M.M[2][1]) * s;
		this->Y = (M.M[2][0] - M.M[0][2]) * s;
		this->Z = (M.M[0][1] - M.M[1][0]) * s;
	}
	else
	{
		// 迹为负的分支 / Branch for a negative trace
		int i = 0;

		if (M.M[1][1] > M.M[0][0])
			i = 1;

		if (M.M[2][2] > M.M[i][i])
			i = 2;

		const int nxt[3] = { 1, 2, 0 };
		const int j = nxt[i];
		const int k = nxt[j];

		s = M.M[i][i] - M.M[j][j] - M.M[k][k] + 1.0f;

		float InvS = InvSqrt(s);

		float qt[4];
		qt[i] = 0.5f * (1.f / InvS);

		s = 0.5f * InvS;

		qt[3] = (M.M[j][k] - M.M[k][j]) * s;
		qt[j] = (M.M[i][j] + M.M[j][i]) * s;
		qt[k] = (M.M[i][k] + M.M[k][i]) * s;

		this->X = qt[0];
		this->Y = qt[1];
		this->Z = qt[2];
		this->W = qt[3];
	}
}