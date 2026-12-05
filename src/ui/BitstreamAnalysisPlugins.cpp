#include "ui/BitstreamAnalysis.h"
#include "runtime/PortableLayout.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QTreeWidget>

namespace vsr {
namespace {
constexpr char pluginRunner[] = R"JS(
const vm = require('node:vm');
let request = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', chunk => request += chunk);
process.stdin.on('end', () => {
  const context = vm.createContext({}, {codeGeneration:{strings:false,wasm:false}});
  vm.runInContext('const input = JSON.parse(' + JSON.stringify(request) + ');' + supports, context);
  const output = [];
  for (const script of JSON.parse(request).scripts) {
    try {
      vm.runInContext(script, context, {timeout: 150});
      output.push(...JSON.parse(vm.runInContext('JSON.stringify(evaluatePlugins())', context, {timeout: 150})));
    } catch (error) {
      output.push({n: String(error.message).slice(0, 500)});
      vm.runInContext('plugins.length = 0', context, {timeout: 150});
    }
  }
  process.stdout.write(JSON.stringify(output).slice(0, 120000));
});
const supports = String.raw`
const plugins = [];
const CodecScope = {registerPlugin(plugin) { if (typeof plugin?.parse === "function") plugins.push(plugin); }};
const window = {CodecScope};
function reader(hex) {
  const bytes = Uint8Array.from(hex.match(/../g) || [], digit => parseInt(digit,16));
  return {
    bytes, bitPos:0,
    get bitsLeft() { return Math.max(0, bytes.length * 8 - this.bitPos); },
    readBits(n) {
      let value = 0;
      for (let i = 0; i < Math.min(n,32); ++i) {
        const p = this.bitPos++;
        value = (value << 1) | ((bytes[p >> 3] >> (7 - (p & 7))) & 1);
      }
      return value >>> 0;
    },
    readU(n) { return this.readBits(n); },
    readUe() {
      let leading = 0;
      while (this.bitsLeft && this.readBits(1) === 0 && leading < 31) ++leading;
      return leading < 31 ? (2 ** leading - 1 + this.readBits(leading)) >>> 0 : 0;
    },
    readSe() { const n = this.readUe(); return n & 1 ? -((n + 1) >> 1) : n >> 1; }
  };
}
function tree(node, depth = 0) {
  if (depth >= 20 || node == null) return null;
  if (typeof node !== "object") return {n: String(node).slice(0, 500)};
  const name = String(node.name ?? node.n ?? "");
  const suffix = node.value === undefined ? "" : ": " + String(node.value);
  return {
    n: (name + suffix).slice(0, 500),
    c: (node.children ?? node.c ?? []).slice(0, 512).map(item => tree(item, depth + 1)).filter(Boolean)
  };
}
function evaluatePlugins() {
  const rows = [];
  for (const plugin of plugins.splice(0)) {
    if (plugin.codec && plugin.codec !== input.codec) continue;
    const types = plugin.nalTypes ?? [plugin.nalType], payloadTypes = plugin.payloadTypes ?? [plugin.payloadType];
    const sei = input.payloadType >= 0 && payloadTypes.includes(input.payloadType);
    if (!sei && !types.includes(input.nalType)) continue;
    const bits = reader(sei ? input.payload : input.nal);
    const meta = {codec: input.codec, nalType: input.nalType, payloadSize: bits.bytes.length, bitReader: bits};
    if (sei) meta.payloadType = input.payloadType;
    const result = plugin.parse(bits, meta);
    if (result != null) rows.push(tree({name: result.name ?? plugin.name ?? "Plugin", children: Array.isArray(result) ? result : result.children}));
  }
  return rows;
}
`;
)JS";

void addPluginFields(QTreeWidgetItem *parent, const QJsonObject &field)
{
    auto *item = new QTreeWidgetItem(parent, {field.value("n").toString()});
    for (const auto &child : field.value("c").toArray()) addPluginFields(item, child.toObject());
}
}

void BitstreamAnalysis::configurePlugins()
{
    if (plugins_.isEmpty()) {
        auto settings = rendererSettings();
        plugins_ = settings.value("codecscope/plugins").toStringList();
        const auto disabled = settings.value("codecscope/disabledPlugins").toStringList();
        disabledPlugins_ = QSet<QString>(disabled.begin(), disabled.end());
    }
    QMenu menu(this);
    const auto load = menu.addAction(tr("+ Load .js plugin file"));
    QHash<QAction *, QString> removeActions, toggleActions;
    for (const auto &file : plugins_) {
        auto *entry = menu.addMenu(QFileInfo(file).fileName());
        entry->setToolTip(file);
        auto *enabled = entry->addAction(tr("Enabled"));
        enabled->setCheckable(true);
        enabled->setChecked(!disabledPlugins_.contains(file));
        toggleActions.insert(enabled, file);
        removeActions.insert(entry->addAction(tr("Remove")), file);
    }
    const auto chosen = menu.exec(QCursor::pos());
    if (!chosen) return;
    if (chosen == load) {
        const auto file = QFileDialog::getOpenFileName(this, tr("Load CodecScope plugin"), {}, tr("JavaScript files (*.js)"));
        if (file.isEmpty()) return;
        if (!plugins_.contains(file)) plugins_.append(file);
        disabledPlugins_.remove(file);
    } else if (toggleActions.contains(chosen)) {
        const auto file = toggleActions.value(chosen);
        if (chosen->isChecked()) disabledPlugins_.remove(file);
        else disabledPlugins_.insert(file);
    } else {
        const auto file = removeActions.value(chosen);
        plugins_.removeAll(file);
        disabledPlugins_.remove(file);
    }
    auto settings = rendererSettings();
    settings.setValue("codecscope/plugins", plugins_);
    settings.setValue("codecscope/disabledPlugins", disabledPlugins_.values());
    if (selectedUnit_ >= 0) showUnit(unitRows_.value(selectedUnit_));
}

void BitstreamAnalysis::runPlugins(int index, const QByteArray &data)
{
    auto plugins = plugins_;
    auto disabled = disabledPlugins_;
    if (plugins.isEmpty()) {
        auto settings = rendererSettings();
        plugins = settings.value("codecscope/plugins").toStringList();
        const auto paths = settings.value("codecscope/disabledPlugins").toStringList();
        disabled = QSet<QString>(paths.begin(), paths.end());
    }
    if (plugins.isEmpty() || index < 0 || index >= units_.size() || data.isEmpty()) return;
    const int prefix = data.startsWith(QByteArray::fromHex("00000001")) ? 4
        : data.startsWith(QByteArray::fromHex("000001")) ? 3 : 0;
    if (prefix == 0 || data.size() <= prefix + 2) return;
    const auto codec = codec_ == "h264" ? QStringLiteral("avc") : codec_;
    const int type = units_[index].toObject().value("type").toInt(-1);
    const auto nal = data.mid(prefix + (codec == "avc" ? 1 : 2));
    QByteArray payload;
    int payloadType = -1;
    const bool sei = (codec == "avc" && type == 6) || (codec == "hevc" && (type == 39 || type == 40))
        || (codec == "vvc" && (type == 23 || type == 24));
    if (sei) {
        for (qsizetype at = 0; at < nal.size(); ++at) {
            if (at >= 2 && nal[at] == 3 && nal[at - 1] == 0 && nal[at - 2] == 0) continue;
            payload.append(nal[at]);
        }
        int at = 0;
        const auto read = [&] {
            int sum = 0;
            while (at < payload.size() && quint8(payload[at]) == 255) { ++at; sum += 255; }
            return at < payload.size() ? sum + quint8(payload[at++]) : -1;
        };
        payloadType = read();
        const int size = read();
        if (size < 0 || size > payload.size() - at) payloadType = -1;
        else payload = payload.mid(at, size);
    }
    QJsonArray scripts;
    for (const auto &file : plugins) {
        if (disabled.contains(file)) continue;
        QFile input(file);
        if (input.open(QIODevice::ReadOnly) && input.size() <= 256 * 1024)
            scripts.append(QString::fromUtf8(input.readAll()));
    }
    if (scripts.isEmpty()) return;
    const auto node = QDir(QCoreApplication::applicationDirPath()).filePath("tools/agent/node.exe");
    if (!QFileInfo(node).isFile()) { status_->setText(tr("CodecScope plugins require the bundled Node runtime.")); return; }
    if (pluginProcess_) {
        pluginProcess_->disconnect(this);
        pluginProcess_->kill();
        pluginProcess_->deleteLater();
    }
    const auto bytes = QJsonDocument(QJsonObject{{"codec", codec}, {"nalType", type}, {"payloadType", payloadType},
        {"nal", QString::fromLatin1(nal.toHex())}, {"payload", QString::fromLatin1(payload.toHex())}, {"scripts", scripts}}).toJson(QJsonDocument::Compact);
    auto *process = new QProcess(this);
    pluginProcess_ = process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("NODE_OPTIONS");
    environment.remove("NODE_PATH");
    process->setProcessEnvironment(environment);
    connect(process, &QProcess::started, this, [process, bytes] { process->write(bytes); process->closeWriteChannel(); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        pluginProcess_.clear();
        process->deleteLater();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, process, index](int code, QProcess::ExitStatus) {
            pluginProcess_.clear();
            process->deleteLater();
            if (code || selectedUnit_ != index) return;
            for (const auto &entry : QJsonDocument::fromJson(process->readAllStandardOutput()).array())
                addPluginFields(syntax_->invisibleRootItem(), entry.toObject());
            filterSyntax();
        });
    QTimer::singleShot(2500, process, [process] { if (process->state() != QProcess::NotRunning) process->kill(); });
    process->start(node, {"--permission", "--max-old-space-size=64", "-e", QString::fromUtf8(pluginRunner)});
}
}
