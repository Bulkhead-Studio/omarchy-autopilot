// Exercise Qt's real Keys.onPressed route inside an offscreen QQuickView.
// No global keyboard access or desktop events. The editor has no audio sink.
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickView>
#include <cstdio>

int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  QQuickView w;
  w.setSource(
      QUrl::fromLocalFile(QFileInfo("PilotEdit.qml").absoluteFilePath()));
  if (w.status() != QQuickView::Ready)
    return 2;
  w.resize(480, 150);
  w.show();
  auto *edit = w.rootObject();
  edit->forceActiveFocus();
  app.processEvents();
  struct Case {
    QString from, to, raw, expected;
  };
  const Case cases[] = {
      {"il", "us", "יקךךם ים' שרק טםו", "hello how are you"},
      {"us", "il", "akuo guko", "שלום עולם"},
      {"us", "ru", "ghbdtn vbh", "привет мир"},
      {"ru", "us", "руддщ цщкдв", "hello world"},
      {"ru", "il", "флгщ пглщ", "שלום עולם"},
      {"il", "ru", "עינגאמ הני", "привет мир"},
  };
  for (const auto &test : cases) {
    edit->setProperty("text", "");
    edit->setProperty("activeLayout", test.from);
    for (QChar c : test.raw) {
      QKeyEvent down(QEvent::KeyPress, c.unicode(), Qt::NoModifier, QString(c));
      QCoreApplication::sendEvent(&w, &down);
      QKeyEvent up(QEvent::KeyRelease, c.unicode(), Qt::NoModifier, QString(c));
      QCoreApplication::sendEvent(&w, &up);
    }
    if (edit->property("to").toString() != test.to ||
        edit->property("text").toString() != test.expected)
      return 3;
    // Undo can beat the compositor's layout-change notification.
    QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
    QCoreApplication::sendEvent(&w, &undo);
    if (edit->property("text").toString() != test.raw)
      return 4;
  }
  puts("Verified Qt key events and immediate Ctrl+Z in all six directions");
}
