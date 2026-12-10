// PacingLog.hpp - header-only diagnostic logger for projectM pacing analysis.
// Same header is used in the 3.x addon build and the 4.x standalone build so the CSVs are comparable.
//
// Env vars (all optional):
//   PM_PACING_LOG   = full path of the CSV      (default: <tag>_pacing.csv in the working dir)
//   PM_PACING_SECS  = stop logging after N sec  (default 120, 0 = unlimited)
//   PM_PACING_OFF   = 1 to disable
#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace pmlog
{
using Clock = std::chrono::steady_clock;

class Csv
{
public:
  Csv(const char* tag, const char* header) : m_tag(tag), m_header(header) {}
  ~Csv() { if (m_f) std::fclose(m_f); }

  // Returns false when logging is off / finished.
  bool Open()
  {
    if (m_done) return false;
    if (m_f) return true;
    const char* off = std::getenv("PM_PACING_OFF");
    if (off && off[0] == '1') { m_done = true; return false; }
    const char* secs = std::getenv("PM_PACING_SECS");
    m_maxSecs = secs ? std::atof(secs) : 120.0;
    std::string path;
    if (const char* p = std::getenv("PM_PACING_LOG")) path = std::string(p) + "." + m_tag + ".csv";
    else path = m_tag + std::string("_pacing.csv");
#ifdef _MSC_VER
    fopen_s(&m_f, path.c_str(), "w");
#else
    m_f = std::fopen(path.c_str(), "w");
#endif
    if (!m_f) { m_done = true; return false; }
    std::fprintf(m_f, "%s\n", m_header);
    m_t0 = Clock::now();
    return true;
  }
  double WallMs() const { return std::chrono::duration<double, std::milli>(Clock::now() - m_t0).count(); }
  bool Expired() { if (m_maxSecs > 0 && WallMs() > m_maxSecs * 1000.0) { Close(); return true; } return false; }
  FILE* F() { return m_f; }
  void RowDone() { if (++m_rows % 60 == 0) std::fflush(m_f); }
  void Close() { if (m_f) { std::fclose(m_f); m_f = nullptr; } m_done = true; }

private:
  std::string m_tag; const char* m_header;
  FILE* m_f = nullptr; bool m_done = false; double m_maxSecs = 120; unsigned m_rows = 0;
  Clock::time_point m_t0{};
};

// ---- Per-frame engine log: call ONCE per rendered frame, right after the preset's per-frame code ran. ----
//  tag      : "pm3_addon" or "pm4_standalone"
//  engineTime : the "time" value the preset sees (seconds)
//  frame    : preset frame counter
//  fps      : fps value handed to the engine
//  q1..q3   : q variables after per-frame code (q2 is what this preset feeds into tex3D)
inline void Frame(const char* tag, double engineTime, int frame, int fps,
                  float bass, float mid, float treb, float bassAtt, float midAtt, float trebAtt,
                  float q1, float q2, float q3)
{
  static Csv csv(tag, "wall_ms,dwall_ms,engine_time_s,dtime_ms,frame,fps,bass,mid,treb,bass_att,mid_att,treb_att,q1,q2,q3");
  static double lastWall = -1, lastTime = -1;
  if (!csv.Open() || csv.Expired()) return;
  const double w = csv.WallMs();
  std::fprintf(csv.F(), "%.3f,%.3f,%.5f,%.3f,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f\n",
               w, lastWall < 0 ? 0.0 : w - lastWall, engineTime,
               lastTime < 0 ? 0.0 : (engineTime - lastTime) * 1000.0,
               frame, fps, bass, mid, treb, bassAtt, midAtt, trebAtt, q1, q2, q3);
  lastWall = w; lastTime = engineTime;
  csv.RowDone();
}

// ---- Host side (Kodi Render()) timing. Use the RAII helper at the top of CVisualizationProjectM::Render(). ----
//  Logs: time between Render() calls, time inside renderFrame(), time spent sleeping in the pacer.
class RenderTimer
{
public:
  RenderTimer() : m_start(Clock::now()) {}
  void MarkRenderDone() { m_render = Clock::now(); }
  void MarkPacerDone()
  {
    static Csv csv("pm3_addon_host", "wall_ms,call_interval_ms,render_ms,pacer_sleep_ms");
    static Clock::time_point lastStart{}; static bool have = false;
    if (!csv.Open() || csv.Expired()) return;
    const auto end = Clock::now();
    auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    std::fprintf(csv.F(), "%.3f,%.3f,%.3f,%.3f\n", csv.WallMs(), have ? ms(lastStart, m_start) : 0.0,
                 ms(m_start, m_render), ms(m_render, end));
    lastStart = m_start; have = true;
    csv.RowDone();
  }
private:
  Clock::time_point m_start, m_render{};
};
} // namespace pmlog
