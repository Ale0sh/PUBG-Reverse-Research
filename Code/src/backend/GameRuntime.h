#pragma once

// 后端运行时桥接：进程内运行 DMA 读取链路（进程发现 / UWorld 与相机 / Actors / Players），数据经 GameData 与 Data::GetPlayers() 提供 / Backend runtime bridge: in-process DMA read chain exposing GameData and Data::GetPlayers()

namespace runtime
{
    // 启动后端：初始化偏移与实体表，拉起 DMA 重试与读取线程，不阻塞 UI / Start backend: init offsets and entity tables, then DMA retry and reader threads without blocking UI
    void Start();

    // 停止标志（线程为常驻轮询，进程退出即结束） / Stop flag (detached polling threads end with the process)
    void Stop();

    // 同步屏幕尺寸：WorldToScreen 以 Config.Overlay.ScreenWidth/Height 为投影中心 / Sync screen size: WorldToScreen uses Config.Overlay.ScreenWidth/Height as projection center
    void SetScreenSize(int W, int H);
    void GetScreenSize(int& W, int& H);

    // 每帧绘制前同步相机，保证投影相机与当前画面同帧 / Sync camera before each frame so projection matches the current frame
    void SyncCamera();

    // 是否已进入对局场景（UWorld/Level/ActorArray 链路可用） / Whether the match scene is active (UWorld/Level/ActorArray chain valid)
    bool InGame();

    // 当前场景名，供 UI 显示：FindProcess / Lobby / Gaming / Current scene name for UI: FindProcess / Lobby / Gaming
    const char* SceneName();
}