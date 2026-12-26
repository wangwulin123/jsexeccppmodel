#include "jsapi_qt/web_container.h"

#include <QPalette>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>

#include <utility>

#include "jsapi_cef/runtime.h"
#include "jsapi_qt/runtime.h"

namespace jsapi {
namespace qt {

struct WebContainer::Impl {
  Runtime* runtime = nullptr;
  QWidget* owner = nullptr;
  QUrl url;
  bool created = false;
  std::shared_ptr<jsapi::cef::BrowserHandle> browser;
  std::shared_ptr<jsapi::cef::BrowserObserver> observer;
};

WebContainer::WebContainer(Runtime* runtime, QWidget* parent)
    : QWidget(parent), impl_(std::make_unique<Impl>()) {
  impl_->runtime = runtime;
  impl_->owner = this;

  // CEF 的子窗口是原生子窗口，控件必须有独立 HWND 才能被嵌入。
  setAttribute(Qt::WA_NativeWindow);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(320, 240);
  setAutoFillBackground(true);

  QPalette pal = palette();
  pal.setColor(QPalette::Window, Qt::black);
  setPalette(pal);
}

WebContainer::~WebContainer() {
  if (impl_ && impl_->browser) {
    impl_->browser->Close(false);
    impl_->browser.reset();
  }
}

void WebContainer::LoadUrl(const QUrl& url) {
  impl_->url = url;
  if (impl_->created) {
    if (impl_->browser) {
      impl_->browser->LoadUrl(url.toString().toStdString());
    }
    return;
  }
  EnsureBrowser();
}

void WebContainer::SetObserver(
    std::shared_ptr<jsapi::cef::BrowserObserver> observer) {
  impl_->observer = std::move(observer);
}

bool WebContainer::browser_created() const { return impl_->created; }

QUrl WebContainer::url() const { return impl_->url; }

void WebContainer::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  // 延后一轮事件循环再建：show() 期间上级布局可能还没算完，此刻读到的
  // width()/height() 是旧值，CEF 子窗口就会建成错误大小。
  QTimer::singleShot(0, this, [this] { EnsureBrowser(); });
}

void WebContainer::EnsureBrowser() {
  if (impl_->created || impl_->url.isEmpty()) {
    return;
  }
  if (!impl_->runtime || !impl_->runtime->initialized()) {
    return;
  }
  // 必须等控件已加入父级布局并可见：否则读到的 width()/height() 是无父级
  // 顶层控件的默认值（640x480），CEF 子窗口会按这个错误尺寸建死。
  if (!isVisible()) {
    return;
  }
  impl_->created = true;

  jsapi::cef::BrowserOptions options;
  options.parent_handle = reinterpret_cast<void*>(
      static_cast<quintptr>(impl_->owner->winId()));
  options.x = 0;
  options.y = 0;
  options.width = impl_->owner->width();
  options.height = impl_->owner->height();
  options.device_scale_factor = impl_->owner->devicePixelRatioF();
  options.url = impl_->url.toString().toStdString();
  options.observer = impl_->observer;

  impl_->browser = impl_->runtime->core()->CreateBrowser(options);
  if (!impl_->browser) {
    impl_->created = false;
  }
}

void WebContainer::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  if (!impl_->created) {
    // 布局阶段（addTab / show）尺寸刚确定：满足可见条件时按最终尺寸创建。
    EnsureBrowser();
    return;
  }
  if (impl_->browser) {
    // 浏览器异步创建期间的尺寸由 BrowserHandle 内部缓存，不会丢。
    impl_->browser->Resize(0, 0, width(), height(), devicePixelRatioF());
  }
}

}  // namespace qt
}  // namespace jsapi
