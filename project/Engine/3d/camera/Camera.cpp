#include "Camera.h"
#include"WinApp.h"
namespace SVEngine {

Camera::Camera() {
	transform_ = {
	    {1.0f, 1.0f, 1.0f  },
	    {0.0f, 0.0f, 0.0f  },
	    {0.0f, 4.0f, -10.0f}
	};
	fovY_ = 0.45f;
	aspectRatio_ = {float(WinApp::kClientWidth) / float(WinApp::kClientHeight)};
	nearClip_ = 0.1f;
	farClip_ = 100.0f;
	worldMatrix_ = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	viewMatrix_ = Inverse(worldMatrix_);
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
	viewProjectionMatrix_ = Multiply(viewMatrix_, projectionMatrix_);
}
/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void Camera::Update() {
	worldMatrix_ = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	viewMatrix_ = Inverse(worldMatrix_);
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
	viewProjectionMatrix_ = Multiply(viewMatrix_, projectionMatrix_);
}

} // namespace SVEngine
