#pragma once

void roomInit();
void roomUpdate();

// Điểm gọi cho bộ quản lý nguồn của Duy trong luồng chính.
// Chỉ ngắt nguồn cảm biến sau khi suspendModules() thành công.
// Cấp lại nguồn và pull-up Wire1 trước khi gọi resumeModules().
bool suspendModules();
bool resumeModules();
