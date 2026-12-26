# iPad 只读 viewer：3D 视图和 Plastic（Phase 3 第 5 步）

![iPad 演示壳](ipad.png)

iPad Air 模拟器里的演示壳，全由核心在 CPU 上画，没有 OpenGL。左：`stage_showcase` 的 3D 视图；中：`plastic_basic` 的 3D 视图；右：`plastic_basic` 的平面视图，绿线是网格。画法与桌面版的 viewer 相同。

![Plastic 的边缘：左桌面，右 CPU](plastic_gl_cpu.png)

`plastic_basic` 第 6 帧变形后的边缘，放大 8 倍。左：桌面版（OpenGL，贴图放大时不插值得到阶梯边）；右：CPU（边缘抗锯齿）。位置相同。桌面版没有变。
