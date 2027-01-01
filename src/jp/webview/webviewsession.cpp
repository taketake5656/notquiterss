// SPDX-License-Identifier: GPL-3.0-or-later
#include "webviewsession.h"

#include "feedbody.h"
#include "app/mainapplication.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QEvent>
#include <QNetworkProxy>
#include <QPointer>
#include <QTimer>
#include <QWidget>

QString WebViewSession::profileDir(bool direct)
{
  return QDir(mainApp->dataDir()).filePath(direct ? QStringLiteral("webview2-direct") : QStringLiteral("webview2"));
}

#ifdef JP_WEBVIEW2

#include <windows.h>
#include <WebView2.h>

#include <atomic>

namespace {
using CreateFunction = HRESULT (STDAPICALLTYPE *)(
    PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
using VersionFunction = HRESULT (STDAPICALLTYPE *)(PCWSTR, LPWSTR *);

HMODULE loader()
{
  // DLLの検索順に頼らず、アプリと同じフォルダのものだけを使う
  static const HMODULE module = [] {
    const QString path = QDir::toNativeSeparators(
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("WebView2Loader.dll")));
    return LoadLibraryW(reinterpret_cast<LPCWSTR>(path.utf16()));
  }();
  return module;
}

template <class T> class ComPtr {
public:
  ComPtr() = default;
  ComPtr(const ComPtr &) = delete;
  ComPtr &operator=(const ComPtr &) = delete;
  ~ComPtr() { reset(); }
  void reset(T *p = nullptr) { if (p_) p_->Release(); p_ = p; }
  void retain(T *p) { if (p) p->AddRef(); reset(p); }
  T *operator->() const { return p_; }
  T *get() const { return p_; }
  T **put() { reset(); return &p_; }
  explicit operator bool() const { return p_; }
private:
  T *p_ = nullptr;
};

QString takeString(LPWSTR s)
{
  const QString result = QString::fromWCharArray(s ? s : L"");
  CoTaskMemFree(s);
  return result;
}

// WRLを使わずに、関数をCOMのコールバックとして渡す
template <class I, class A, class B, class F>
class Callback final : public I {
public:
  Callback(REFIID iid, F f) : iid_(iid), f_(std::move(f)) {}
  virtual ~Callback() = default;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
  {
    if (!object) return E_POINTER;
    if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, iid_)) {
      *object = static_cast<I *>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
  ULONG STDMETHODCALLTYPE Release() override
  {
    const ULONG refs = --refs_;
    if (!refs) delete this;
    return refs;
  }
  HRESULT STDMETHODCALLTYPE Invoke(A a, B b) override { f_(a, b); return S_OK; }
private:
  std::atomic<ULONG> refs_{0};
  const IID iid_;
  F f_;
};

template <class I, class A, class B, class F> I *callback(REFIID iid, F f)
{
  return new Callback<I, A, B, F>(iid, std::move(f));
}
#define JP_HANDLER(Interface, A, B, ...) callback<Interface, A, B>(IID_##Interface, __VA_ARGS__)

QString header(ICoreWebView2HttpResponseHeaders *headers, const wchar_t *name)
{
  LPWSTR value = nullptr;
  if (!headers || FAILED(headers->GetHeader(name, &value))) return {};
  return takeString(value).trimmed();
}

QString hex(HRESULT hr) { return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0')); }

// アプリのプロキシ設定に合わせる。利用者が選んだサイト以外は、設定を無視して直接つながない
void applyProxy(bool direct)
{
  const QNetworkProxy proxy = direct ? QNetworkProxy(QNetworkProxy::NoProxy) : mainApp->networkProxy();
  QByteArray argument;
  if (proxy.type() == QNetworkProxy::NoProxy)
    argument = "--no-proxy-server";
  else if (proxy.type() == QNetworkProxy::HttpProxy || proxy.type() == QNetworkProxy::Socks5Proxy)
    argument = QStringLiteral("--proxy-server=%1://%2:%3")
        .arg(proxy.type() == QNetworkProxy::Socks5Proxy ? QStringLiteral("socks5") : QStringLiteral("http"),
             proxy.hostName()).arg(proxy.port()).toUtf8();
  if (argument.isEmpty() || argument.contains(' '))
    qunsetenv("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS");
  else
    qputenv("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", argument);
}
}

struct WebViewSession::Private {
  QPointer<QWidget> host;
  Mode mode = Mode::Background;
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> web;
  QUrl feed;          // 取得したいフィード
  QUrl document;      // いま読み込んでいる文書
  quint64 serial = 0; // 前の読み込みの応答を捨てるための番号
  bool responded = false;
  UINT64 navigation = 0; // 読み込みの番号。0は開始の通知を待っている間

  void resize()
  {
    if (!controller || !host) return;
    RECT bounds;
    GetClientRect(reinterpret_cast<HWND>(host->winId()), &bounds);
    controller->put_Bounds(bounds);
  }
  void start()
  {
    document = feed;
    responded = false;
    navigation = 0;
    const QString url = QString::fromUtf8(feed.toEncoded(QUrl::RemoveFragment | QUrl::RemoveUserInfo));
    web->Navigate(reinterpret_cast<LPCWSTR>(url.utf16()));
  }
};

bool WebViewSession::available()
{
  static const bool found = [] {
    const HMODULE module = loader();
    const auto version = module ? reinterpret_cast<VersionFunction>(reinterpret_cast<void *>(
        GetProcAddress(module, "GetAvailableCoreWebView2BrowserVersionString"))) : nullptr;
    LPWSTR text = nullptr;
    return version && SUCCEEDED(version(nullptr, &text)) && !takeString(text).isEmpty();
  }();
  return found;
}

WebViewSession::WebViewSession(QWidget *host, Mode mode, bool direct, QObject *parent)
  : QObject(parent)
  , d(new Private)
{
  d->host = host;
  d->mode = mode;
  host->installEventFilter(this);

  const QPointer<WebViewSession> self(this);
  const auto fail = [self](const QString &what, HRESULT hr) {
    qWarning() << "WebView2:" << what << hex(hr);
    // 作成中のコールバックの中で部品が消されないよう、後で知らせる
    if (self) QMetaObject::invokeMethod(self, [self, hr] {
      if (self) emit self->sessionFailed(tr("Could not start the verification browser (%1).").arg(hex(hr)));
    }, Qt::QueuedConnection);
  };

  const HMODULE module = loader();
  const auto create = module ? reinterpret_cast<CreateFunction>(reinterpret_cast<void *>(
      GetProcAddress(module, "CreateCoreWebView2EnvironmentWithOptions"))) : nullptr;
  if (!create) { fail(QStringLiteral("loader"), HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)); return; }

  const auto configure = [self, fail](ICoreWebView2Controller *controller) {
    Private *d = self->d.get();
    d->controller.retain(controller);
    if (FAILED(controller->get_CoreWebView2(d->web.put()))) return fail(QStringLiteral("view"), E_FAIL);
    ICoreWebView2 *web = d->web.get();
    const bool background = d->mode == Mode::Background;
    EventRegistrationToken token;

    ComPtr<ICoreWebView2Settings> settings;
    if (SUCCEEDED(web->get_Settings(settings.put()))) {
      settings->put_AreHostObjectsAllowed(FALSE);
      settings->put_IsWebMessageEnabled(FALSE);
      if (background) settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    }

    web->add_NavigationStarting(JP_HANDLER(ICoreWebView2NavigationStartingEventHandler,
        ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *,
        [self](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) {
      LPWSTR uri = nullptr;
      args->get_Uri(&uri);
      const QUrl target(takeString(uri));
      if (!self) { args->put_Cancel(TRUE); return; }
      Private *d = self->d.get();
      // 中断した前の読み込みの通知が、遅れて届くことがある
      UINT64 navigation = 0;
      BOOL redirected = FALSE;
      args->get_NavigationId(&navigation);
      args->get_IsRedirected(&redirected);
      if (d->feed.isEmpty() || (redirected && navigation != d->navigation)) {
        args->put_Cancel(TRUE);
        return;
      }
      d->navigation = navigation;
      const bool http = target.scheme() == QLatin1String("http") || target.scheme() == QLatin1String("https");
      if (!http || (d->mode == Mode::Background && !FeedBody::sameSite(d->feed, target))) {
        args->put_Cancel(TRUE);
        if (d->mode == Mode::Background) {
          d->responded = true;
          QMetaObject::invokeMethod(self, [self] {
            if (self) emit self->loadFailed(tr("The feed redirects to another site."));
          }, Qt::QueuedConnection);
        }
        return;
      }
      d->document = target.adjusted(QUrl::RemoveFragment);
    }), &token);

    web->add_NavigationCompleted(JP_HANDLER(ICoreWebView2NavigationCompletedEventHandler,
        ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *,
        [self](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) {
      BOOL success = FALSE;
      COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
      args->get_IsSuccess(&success);
      args->get_WebErrorStatus(&status);
      // 応答があったものは responseReceived で知らせ済み
      UINT64 navigation = 0;
      args->get_NavigationId(&navigation);
      if (!self || success || navigation != self->d->navigation || self->d->responded ||
          status == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) return;
      const quint64 serial = self->d->serial;
      QMetaObject::invokeMethod(self, [self, serial, status] {
        if (self && self->d->serial == serial)
          emit self->loadFailed(tr("The verification browser could not load the feed (error %1).").arg(int(status)));
      }, Qt::QueuedConnection);
    }), &token);

    web->add_NewWindowRequested(JP_HANDLER(ICoreWebView2NewWindowRequestedEventHandler,
        ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *,
        [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) { args->put_Handled(TRUE); }), &token);

    web->add_PermissionRequested(JP_HANDLER(ICoreWebView2PermissionRequestedEventHandler,
        ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *,
        [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) {
      args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
    }), &token);

    web->add_ProcessFailed(JP_HANDLER(ICoreWebView2ProcessFailedEventHandler,
        ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *,
        [fail](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) {
      COREWEBVIEW2_PROCESS_FAILED_KIND kind;
      if (FAILED(args->get_ProcessFailedKind(&kind))) return;
      // 補助プロセスの異常はブラウザが自分で立て直す
      if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
          kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
          kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
        fail(QStringLiteral("process"), E_ABORT);
    }), &token);

    ComPtr<ICoreWebView2_4> web4;
    if (SUCCEEDED(web->QueryInterface(IID_ICoreWebView2_4, reinterpret_cast<void **>(web4.put())))) {
      web4->add_DownloadStarting(JP_HANDLER(ICoreWebView2DownloadStartingEventHandler,
          ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *,
          [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) {
        args->put_Cancel(TRUE);
        args->put_Handled(TRUE);
      }), &token);
    }
    ComPtr<ICoreWebView2_10> web10;
    if (background &&
        SUCCEEDED(web->QueryInterface(IID_ICoreWebView2_10, reinterpret_cast<void **>(web10.put())))) {
      web10->add_BasicAuthenticationRequested(JP_HANDLER(ICoreWebView2BasicAuthenticationRequestedEventHandler,
          ICoreWebView2 *, ICoreWebView2BasicAuthenticationRequestedEventArgs *,
          [](ICoreWebView2 *, ICoreWebView2BasicAuthenticationRequestedEventArgs *args) {
        args->put_Cancel(TRUE);
      }), &token);
    }

    ComPtr<ICoreWebView2_2> web2;
    if (FAILED(web->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void **>(web2.put()))))
      return fail(QStringLiteral("version"), E_NOINTERFACE);
    web2->add_WebResourceResponseReceived(JP_HANDLER(ICoreWebView2WebResourceResponseReceivedEventHandler,
        ICoreWebView2 *, ICoreWebView2WebResourceResponseReceivedEventArgs *,
        [self](ICoreWebView2 *, ICoreWebView2WebResourceResponseReceivedEventArgs *args) {
      if (!self) return;
      ComPtr<ICoreWebView2WebResourceRequest> request;
      ComPtr<ICoreWebView2WebResourceResponseView> view;
      if (FAILED(args->get_Request(request.put())) || FAILED(args->get_Response(view.put()))) return;
      LPWSTR uri = nullptr;
      request->get_Uri(&uri);
      WebViewResponse response;
      response.url = QUrl(takeString(uri)).adjusted(QUrl::RemoveFragment);
      // 画像やスクリプトの応答は見ない
      if (response.url != self->d->document) return;

      view->get_StatusCode(&response.status);
      ComPtr<ICoreWebView2HttpResponseHeaders> headers;
      view->get_Headers(headers.put());
      response.contentType = header(headers.get(), L"content-type");
      response.challenge = header(headers.get(), L"cf-mitigated")
                               .compare(QLatin1String("challenge"), Qt::CaseInsensitive) == 0;
      if (response.status >= 300 && response.status < 400 && response.status != 304) return;

      self->d->responded = true;
      const quint64 serial = self->d->serial;
      const auto deliver = [self, serial](const WebViewResponse &result) {
        QMetaObject::invokeMethod(self, [self, serial, result] {
          if (self && self->d->serial == serial) emit self->responseReceived(result);
        }, Qt::QueuedConnection);
      };
      if (response.status != 200 || response.challenge) return deliver(response);

      const HRESULT hr = view->GetContent(JP_HANDLER(ICoreWebView2WebResourceResponseViewGetContentCompletedHandler,
          HRESULT, IStream *, [self, deliver, response](HRESULT result, IStream *stream) mutable {
        if (!self) return;
        if (SUCCEEDED(result) && stream) {
          QByteArray chunk(64 * 1024, Qt::Uninitialized);
          ULONG read = 0;
          while (SUCCEEDED(stream->Read(chunk.data(), ULONG(chunk.size()), &read)) && read) {
            if (response.body.size() + qsizetype(read) > BodyLimit) {
              response.tooLarge = true;
              response.body.clear();
              break;
            }
            response.body.append(chunk.constData(), read);
          }
        } else {
          qWarning() << "WebView2: content" << hex(result);
        }
        deliver(response);
      }));
      if (FAILED(hr)) deliver(response);
    }), &token);

    d->resize();
    if (d->feed.isValid()) d->start();
  };

  applyProxy(direct);
  QDir().mkpath(profileDir(direct));
  const QString profile = QDir::toNativeSeparators(profileDir(direct));
  const HRESULT hr = create(nullptr, reinterpret_cast<LPCWSTR>(profile.utf16()), nullptr,
      JP_HANDLER(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
          HRESULT, ICoreWebView2Environment *, [self, fail, configure](HRESULT result, ICoreWebView2Environment *environment) {
    if (!self) return;
    if (FAILED(result) || !environment) return fail(QStringLiteral("environment"), result);
    if (!self->d->host) return fail(QStringLiteral("host"), E_ABORT);
    const HRESULT started = environment->CreateCoreWebView2Controller(
        reinterpret_cast<HWND>(self->d->host->winId()),
        JP_HANDLER(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
            HRESULT, ICoreWebView2Controller *, [self, fail, configure](HRESULT made, ICoreWebView2Controller *controller) {
      if (!self) { if (controller) controller->Close(); return; }
      if (FAILED(made) || !controller) return fail(QStringLiteral("controller"), made);
      configure(controller);
    }));
    if (FAILED(started)) fail(QStringLiteral("controller"), started);
  }));
  if (FAILED(hr)) fail(QStringLiteral("environment"), hr);
}

WebViewSession::~WebViewSession()
{
  if (d->controller) d->controller->Close();
}

void WebViewSession::navigate(const QUrl &feed)
{
  ++d->serial;
  d->feed = feed;
  if (d->web) d->start();
}

void WebViewSession::stop()
{
  ++d->serial;
  d->feed.clear();
  d->document.clear();
  d->navigation = 0;
  if (d->web) d->web->Stop();
}

bool WebViewSession::eventFilter(QObject *watched, QEvent *event)
{
  // 実際の窓の大きさが決まってから合わせる
  if (watched == d->host && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
    QTimer::singleShot(0, this, [this] { d->resize(); });
  return QObject::eventFilter(watched, event);
}

#else // JP_WEBVIEW2

struct WebViewSession::Private {};
bool WebViewSession::available() { return false; }
WebViewSession::WebViewSession(QWidget *, Mode, bool, QObject *parent) : QObject(parent) {}
WebViewSession::~WebViewSession() = default;
void WebViewSession::navigate(const QUrl &)
{
  QMetaObject::invokeMethod(this, [this] {
    emit sessionFailed(tr("Could not start the verification browser (%1).").arg(QStringLiteral("unsupported")));
  }, Qt::QueuedConnection);
}
void WebViewSession::stop() {}
bool WebViewSession::eventFilter(QObject *watched, QEvent *event) { return QObject::eventFilter(watched, event); }

#endif // JP_WEBVIEW2
