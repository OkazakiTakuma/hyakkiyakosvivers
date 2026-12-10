#pragma once
#include "Matrix.h"
#include "Vector.h"

namespace SVEngine {

class Camera {
public:
	Camera();
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();
	const Vector3& GetTranslate() { return transform_.translate; }
	void SetTranslate(const Vector3& newTransform) { transform_.translate = newTransform; }
	const Vector3& GetRotate() { return transform_.rotate; }
	void SetRotate(const Vector3& newTransformRotate) { transform_.rotate = newTransformRotate; }
	void SetFovY(float fovY) { fovY_ = fovY; }
	void SetAspectRatio(float aspect) { aspectRatio_ = aspect; }
	void SetNearClip(float nearC) { nearClip_ = nearC; }
	void SetFarClip(float farC) { farClip_ = farC; }
	float GetFovY() const { return fovY_; }
	float GetAspectRatio() const { return aspectRatio_; }
	float GetNearClip() const { return nearClip_; }
	float GetFarClip() const { return farClip_; }

	const Matrix4x4& GetWorldMatrix() const { return worldMatrix_; }
	const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
	const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
	const Matrix4x4& GetViewProjectionMatrix() const { return viewProjectionMatrix_; }



private:
	EulerTransform transform_ = {
	    {1.0f, 1.0f, 1.0f  },
	    {0.0f, 0.0f, 0.0f  },
	    {0.0f, 4.0f, -10.0f}
	};
	Matrix4x4 worldMatrix_;
	Matrix4x4 viewMatrix_;
	Matrix4x4 projectionMatrix_;
	Matrix4x4 viewProjectionMatrix_;
	float fovY_;
	float aspectRatio_;
	float nearClip_;
	float farClip_;
};

} // namespace SVEngine
