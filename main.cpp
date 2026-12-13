#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QUrlQuery>
#include <QRegularExpression>
#include <cstdio>
#include <windows.h>

namespace {
using Json = QJsonObject;
QByteArray config(const QString &dir,const QString &fileName) {
    QFile file(dir+"/nile/"+fileName);
    return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
}
bool valid(const QString &id) {
    static const QRegularExpression pattern("^[A-Za-z0-9](?:[A-Za-z0-9_.:-]{0,198}[A-Za-z0-9_-])?$");
    return pattern.match(id).hasMatch();
}
void send(Json message) {
    message["jsonrpc"]="2.0";
    const auto line=QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n';
    fwrite(line.constData(),1,line.size(),stdout);
    fflush(stdout);
}
Json snapshot(const QString &dir) {
    const auto user=QJsonDocument::fromJson(config(dir,"current_user.json")).object();
    Json games;
    for (const auto &value:QJsonDocument::fromJson(config(dir,"installed.json")).array()) {
        const auto item=value.toObject();
        const auto path=item["path"].toString();
        if (QDir::isAbsolutePath(path) && QFileInfo(path).isDir())
            games[item["id"].toString()]=Json{{"path",path},{"bytes",item["size"].toInteger()}};
    }
    return {{"account",user["user_id"].toString()},{"installed",games}};
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    // stdin stays open for control notifications while a download is running.
    setvbuf(stdin,nullptr,_IONBF,0);
    char line[65536];
    if (!fgets(line,sizeof(line),stdin)) return 1;
    const auto req=QJsonDocument::fromJson(line).object();
    const auto id=req.value("id");
    const auto method=req["method"].toString();
    const auto params=req["params"].toObject();
    auto reply=[id](Json result) { send({{"id",id},{"result",result}}); return 0; };
    auto error=[id](int code,QString message) {
        send({{"id",id},{"error",Json{{"code",code},{"message",message}}}});
        return 1;
    };
    if (req["jsonrpc"]!="2.0" || !id.isDouble()) return error(-32600,"Invalid request");
    const auto dir=qEnvironmentVariable("GAMEBOX_PLUGIN_DATA");
    if (!QDir::isAbsolutePath(dir) || !QDir().mkpath(dir)) return error(-32001,"Data directory unavailable");
    const auto state=snapshot(dir);
    const auto account=state["account"].toString();
    if (method=="initialize" || method=="getAccount" || method=="getInstalledGames") {
        auto result=state;
        result["apiVersion"]=1;
        return reply(result);
    }
    const auto game=params["gameId"].toString();
    const bool download=method=="install" || method=="verify" || method=="resumeDownload";
    QStringList args;
    QByteArray previous;
    if (method=="beginAuthentication" && account.isEmpty()) {
        args={"auth","--login","--non-interactive"};
    } else if (method=="authenticate" && account.isEmpty()) {
        const auto challenge=params["challenge"].toObject();
        const auto code=params["code"].toString();
        if (code.isEmpty() || code.startsWith('-') || code.size()>2048 ||
            challenge["code_verifier"].toString().isEmpty()) return error(-32602,"Invalid authorization");
        args={"register","--code",code,"--client-id",challenge["client_id"].toString(),
              "--code-verifier",challenge["code_verifier"].toString(),"--serial",challenge["serial"].toString()};
    } else if (method=="logout") args={"auth","--logout"};
    else if (method=="getLibrary") {
        if (account.isEmpty()) return error(-32003,"Login required");
        previous=config(dir,"syncpoint.raw");
        args={"library","sync","--force"};
    } else {
        if (!valid(game)) return error(-32602,"Invalid game");
        if (account.isEmpty() || params["account"].toString()!=account) return error(-32003,"Account mismatch");
        if (download) {
            const auto path=params["installPath"].toString();
            if (!QDir::isAbsolutePath(path)) return error(-32602,"Invalid path");
            args={(method=="verify" || params["repair"].toBool())?"verify":"install",game,"--path",path};
        } else if (method=="getDownloadSize") args={"install",game,"--info","--json"};
        else if (method=="launch") args={"launch",game};
        else if (method=="uninstall") args={"uninstall",game};
        else return error(-32601,"Unknown method");
    }

    QProcess cli;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("NILE_CONFIG_PATH",dir);
    env.insert("PYTHONIOENCODING","utf-8");
    cli.setProcessEnvironment(env);
    cli.setProgram(app.applicationDirPath()+"/dependencies/nile.exe");
    cli.setArguments(args);
    cli.setStandardInputFile(QProcess::nullDevice());
    cli.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *p){p->flags|=CREATE_NO_WINDOW;});
    if (method=="launch") {
        cli.setStandardOutputFile(QProcess::nullDevice());
        cli.setStandardErrorFile(QProcess::nullDevice());
        if (!cli.startDetached()) return error(-32004,"Launch failed");
        return reply({});
    }
    QByteArray err,body;
    Json progress{{"downloadId",params.value("downloadId")},{"status","downloading"}};
    auto drain=[&] {
        const auto data=cli.readAllStandardOutput(),logs=cli.readAllStandardError();
        if (!download) {
            if (method=="beginAuthentication" || method=="getDownloadSize") body+=data;
            return;
        }
        err+=logs;
        static const QRegularExpression pct(R"(Progress:\s*([\d.]+)\s+(\d+)/(\d+))");
        static const QRegularExpression speed(R"(\+ Download\s*-\s*([\d.]+) MiB/s)");
        while (err.contains('\n')) {
            auto end=err.indexOf('\n');
            const auto line=QString::fromUtf8(err.first(end));
            err.remove(0,end+1);
            auto m=pct.match(line);
            if (m.hasMatch()) {
                progress["progress"]=m.captured(1).toDouble();
                progress["downloadedBytes"]=m.captured(2).toLongLong();
                progress["totalBytes"]=m.captured(3).toLongLong();
            } else if ((m=speed.match(line)).hasMatch()) {
                progress["speedBytes"]=m.captured(1).toDouble()*1048576.;
            } else continue;
            send({{"method","downloadProgress"},{"params",progress}});
        }
        if (err.size()>65536) err.clear();
    };
    cli.start();
    if (!cli.waitForStarted()) return error(-32005,"Helper unavailable");
    while (cli.state()!=QProcess::NotRunning) {
        cli.waitForFinished(150);
        drain();
        DWORD available=0;
        if (download && PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE),nullptr,0,nullptr,&available,nullptr)
            && available && fgets(line,sizeof(line),stdin)) {
            const auto control=QJsonDocument::fromJson(line).object();
            const auto action=control["method"].toString();
            if (control["jsonrpc"]=="2.0" && !control.contains("id")
                && control["params"].toObject()["downloadId"]==params.value("downloadId")
                && (action=="pauseDownload" || action=="cancelDownload")) {
                cli.kill();
                cli.waitForFinished(1000);
                return reply({{"stopped",true}});
            }
        }
        if (body.size()>32*1024*1024) { cli.kill(); return error(-32006,"Response too large"); }
    }
    drain();
    if (cli.exitStatus()!=QProcess::NormalExit || cli.exitCode()!=0) return error(-32007,"Amazon operation failed");
    auto result=snapshot(dir);
    if (method=="beginAuthentication") {
        const auto response=QJsonDocument::fromJson(body).object();
        return reply({{"url",response["url"]},{"client_id",response["client_id"]},
                      {"serial",response["serial"]},{"code_verifier",response["code_verifier"]}});
    }
    if (method=="getDownloadSize")
        return reply({{"bytes",QJsonDocument::fromJson(body).object()["download_size"].toInteger()}});
    if (method=="getLibrary") {
        const auto doc=QJsonDocument::fromJson(config(dir,"library.json"));
        if (!doc.isArray() || result["account"]!=account || previous==config(dir,"syncpoint.raw"))
            return error(-32008,"Invalid library");
        QJsonArray games;
        for (const auto &value : doc.array()) {
            const auto item=value.toObject()["product"].toObject();
            if (!valid(item["id"].toString()) || item["title"].toString().isEmpty()) return error(-32008,"Invalid game");
            games.append(Json{{"app_id",item["id"]},{"name",item["title"]},{"external_uid",item["asin"]}});
        }
        result["games"]=games;
    }
    return reply(result);
}
