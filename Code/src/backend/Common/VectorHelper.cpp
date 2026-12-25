#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include "Data.h"
#include "VectorHelper.h"
#include <Utils/Engine.h>
#include <Utils/ue4math/matrix.h>

FVector VectorHelper::RotateVector(const FMatrix& RotationMatrix, const FVector& Vec) {
	FVector AxisX = RotationMatrix.GetScaledAxisX();
	FVector AxisY = RotationMatrix.GetScaledAxisY();
	FVector AxisZ = RotationMatrix.GetScaledAxisZ();

	return FVector{
		Vec.X * AxisX.X + Vec.Y * AxisY.X + Vec.Z * AxisZ.X,
		Vec.X * AxisX.Y + Vec.Y * AxisY.Y + Vec.Z * AxisZ.Y,
		Vec.X * AxisX.Z + Vec.Y * AxisY.Z + Vec.Z * AxisZ.Z
	};
}

FVector VectorHelper::GetBoneWithRotation(FTransform BoneArray, FTransform ComponentToWorld)
{
	FVector& Bone = BoneArray.Translation;
	if (std::max(std::max(abs(Bone.X), abs(Bone.Y)), abs(Bone.Z)) >= 500)
	{
		return FVector(INFINITY, INFINITY, INFINITY);
	}
	FMatrix Matrix = BoneArray.ToMatrixWithScale() * ComponentToWorld.ToMatrixWithScale();
	return FVector(Matrix._41, Matrix._42, Matrix._43);
}

FVector2D VectorHelper::WorldToScreen(const FVector& WorldLocation) {
	FVector2D ScreenLocation;

	// 输入或相机非法时返回哨兵，避免 NaN 传入绘制层 / Return a sentinel when input or camera is invalid; prevents NaN reaching the render layer
	if (!std::isfinite(WorldLocation.X) || !std::isfinite(WorldLocation.Y) || !std::isfinite(WorldLocation.Z))
		return FVector2D(INFINITY, INFINITY);
	if (!std::isfinite(GameData.Camera.Location.X) || !std::isfinite(GameData.Camera.Location.Y) || !std::isfinite(GameData.Camera.Location.Z))
		return FVector2D(INFINITY, INFINITY);
	if (!std::isfinite(GameData.Camera.Rotation.Pitch) || !std::isfinite(GameData.Camera.Rotation.Yaw) || !std::isfinite(GameData.Camera.Rotation.Roll))
		return FVector2D(INFINITY, INFINITY);
	if (!std::isfinite(GameData.Camera.FOV) || GameData.Camera.FOV <= 1.0f || GameData.Camera.FOV >= 179.0f)
		return FVector2D(INFINITY, INFINITY);

	FMatrix RotationMatrix = GameData.Camera.Rotation.GetMatrix();

	FVector AxisX = RotationMatrix.GetScaledAxisX();
	FVector AxisY = RotationMatrix.GetScaledAxisY();
	FVector AxisZ = RotationMatrix.GetScaledAxisZ();

	FVector vDelta(WorldLocation - GameData.Camera.Location);
	FVector vTransformed(vDelta | AxisY, vDelta | AxisZ, vDelta | AxisX);

	if (!std::isfinite(vTransformed.X) || !std::isfinite(vTransformed.Y) || !std::isfinite(vTransformed.Z))
		return FVector2D(INFINITY, INFINITY);

	// 身后目标直接剔除；旧代码取 Z 绝对值会把身后目标投影到屏幕前方 / Behind targets are rejected early; the old absolute-Z code projected behind targets onto the front of the screen
	if (vTransformed.Z <= 0.0f)
		return FVector2D(INFINITY, INFINITY);

	float ScreenCenterX = GameData.Config.Overlay.ScreenWidth / 2.0f;
	float ScreenCenterY = GameData.Config.Overlay.ScreenHeight / 2.0f;
	float TangentFOV = tanf(ConvertToRadians(GameData.Camera.FOV / 2.0f));

	if (!std::isfinite(TangentFOV) || TangentFOV <= 0.0001f)
		return FVector2D(INFINITY, INFINITY);

	// 近点目标前向分量极小会放大坐标；前向距离钳位到约 2 米下限，夹到边界继续绘制比整帧不画更稳定 / A tiny forward component near the target inflates coordinates; clamp forward distance to a ~2 m floor so edge clipping is steadier than dropping the frame
	const float MinForward = 20.0f;			// 厘米 / Centimeters
	const float SafeForward = (vTransformed.Z < MinForward) ? MinForward : vTransformed.Z;

	ScreenLocation.X = (ScreenCenterX + vTransformed.X * (ScreenCenterX / TangentFOV) / SafeForward);
	ScreenLocation.Y = (ScreenCenterY - vTransformed.Y * (ScreenCenterX / TangentFOV) / SafeForward);

	if (!std::isfinite(ScreenLocation.X) || !std::isfinite(ScreenLocation.Y))
		return FVector2D(INFINITY, INFINITY);

	return ScreenLocation;
}

bool VectorHelper::IsInScreen(const FVector2D WorldToScreen) {
	if ((WorldToScreen.X < -100 || WorldToScreen.X > GameData.Config.Overlay.ScreenWidth + 100 || WorldToScreen.Y < -100 || WorldToScreen.Y > GameData.Config.Overlay.ScreenHeight + 100))
	{
		return false;
	}
	return true;
}

bool VectorHelper::WorldToScreen(FVector Position, FVector2D& Screen, D3DMATRIX ViewMatrix)
{
	float ScreenW = (ViewMatrix._14 * Position.X) + (ViewMatrix._24 * Position.Y) + (ViewMatrix._34 * Position.Z + ViewMatrix._44);
	if (ScreenW < 0.0001f) return FALSE;

	ScreenW = 1 / ScreenW;
	float SightX = static_cast<float>(GameData.Config.Overlay.ScreenWidth) / 2.0f;
	float SightY = static_cast<float>(GameData.Config.Overlay.ScreenHeight) / 2.0f;

	Screen.X = (SightX + (ViewMatrix._11 * Position.X + ViewMatrix._21 * Position.Y + ViewMatrix._31 * Position.Z + ViewMatrix._41) * ScreenW * SightX);
	Screen.Y = (SightY - (ViewMatrix._12 * Position.X + ViewMatrix._22 * Position.Y + ViewMatrix._32 * Position.Z + ViewMatrix._42) * ScreenW * SightY);

	return TRUE;
}

bool VectorHelper::MatrixToScreen(const FVector& objectCoord, FVector2D& returnCoord, const float ViewWorld[4][4]) {
	float SightX = static_cast<float>(GameData.Config.Overlay.ScreenWidth) / 2.0f;
	float SightY = static_cast<float>(GameData.Config.Overlay.ScreenHeight) / 2.0f;
	float ViewWg = ViewWorld[0][3] * objectCoord.X + ViewWorld[1][3] * objectCoord.Y + ViewWorld[2][3] * objectCoord.Z + ViewWorld[3][3];

	if (ViewWg < 0.01) {
		return false;
	}

	ViewWg = 1.0f / ViewWg;

	float BoxXg = SightX + (ViewWorld[0][0] * objectCoord.X + ViewWorld[1][0] * objectCoord.Y + ViewWorld[2][0] * objectCoord.Z + ViewWorld[3][0]) * ViewWg * SightX;
	float BoxYg = SightY - (ViewWorld[0][1] * objectCoord.X + ViewWorld[1][1] * objectCoord.Y + ViewWorld[2][1] * objectCoord.Z + ViewWorld[3][1]) * ViewWg * SightY;

	returnCoord.X = BoxXg;
	returnCoord.Y = BoxYg;

	return true;
}