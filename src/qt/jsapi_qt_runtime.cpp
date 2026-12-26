#include "jsapi_qt/runtime.h"

#include <QThread>

#include <functional>
#include <utility>

namespace jsapi {
namespace qt {

Runtime::Runtime(QApplication* app, const jsapi::cef::RuntimeOptions& options)
    : app_(app), core_(std::make_unique<jsapi::cef::Runtime>(options)) {
  if (!core_->initialized()) {
    return;
  }

  // UI 亲和执行器：声明 ThreadAffinity::UI 的成员（操作 Qt 控件等）由会话线程
  // 阻塞切到 Qt GUI 线程执行后返回。必须阻塞——bridge 在返回后立刻回包。
  core_->SetMainThreadDispatcher([](std::function<void()> task) {
    if (QThread::currentThread() == qApp->thread()) {
      task();
      return;
    }
    QMetaObject::invokeMethod(qApp, std::move(task),
                              Qt::BlockingQueuedConnection);
  });

  // 能力开关：声明宿主支持同步嵌套事件（DispatchEventSync）。
  core_->SetMainThreadPoster([](std::function<void()> task) {
    QMetaObject::invokeMethod(qApp, std::move(task), Qt::QueuedConnection);
  });
}

Runtime::~Runtime() = default;

bool Runtime::initialized() const { return core_ && core_->initialized(); }

jsapi::JsRegistry& Runtime::registry() { return core_->registry(); }

bool Runtime::LoadPlugin(const QString& path,
                         const QString& node_name,
                         QString* error) {
  std::string utf8_error;
  const bool ok = core_->LoadPlugin(path.toStdString(), node_name.toStdString(),
                                    &utf8_error);
  if (!ok && error) {
    *error = QString::fromStdString(utf8_error);
  }
  return ok;
}

}  // namespace qt
}  // namespace jsapi
