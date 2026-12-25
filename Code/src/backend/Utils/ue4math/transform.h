#pragma once
#include "ue4math.h"
#include "vector.h"
#include "quat.h"

struct FMatrix;

struct alignas(16) FTransform {
public:
	struct FQuat                                       Rotation;
	struct FVector                                     Translation;
private:	unsigned char                              UnknownData00[0x4];
public:		struct FVector                             Scale3D;

	FTransform();
	FTransform(const FQuat& Rotation, const FVector& Translation, const FVector& Scale3D);
	static bool AnyHasNegativeScale(const FVector& InScale3D, const FVector& InOtherScale3D);
	static void Multiply(FTransform* OutTransform, const FTransform* A, const FTransform* B);

	static void MultiplyUsingMatrixWithScale(FTransform* OutTransform, const FTransform* A, const FTransform* B);
	static void ConstructTransformFromMatrixWithDesiredScale(const FMatrix& AMatrix, const FMatrix& BMatrix, const FVector& DesiredScale, FTransform& OutTransform);

	FMatrix ToMatrixWithScale() const;

	FTransform operator*(const FTransform& A);

	static FVector GetSafeScaleReciprocal(const FVector& InScale, float Tolerance = SMALL_NUMBER);
	FTransform GetRelativeTransform(const FTransform& Other) const;

	static void GetRelativeTransformUsingMatrixWithScale(FTransform* OutTransform, const FTransform* Base, const FTransform* Relative);
};

static_assert(sizeof(FTransform) == 0x30, "FTransform");
static_assert(offsetof(FTransform, Scale3D) == 0x20, "FTransform");