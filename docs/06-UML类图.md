# 06 · UML 类图与时序图

> 使用 Mermaid 描述（GitHub / VS Code / Typora 可直接渲染）。只列出关键成员，完整定义见源码头文件。

## 1. 核心数据结构层（nx_core）

```mermaid
classDiagram
    class ArrayList~T~ {
        -T* data_
        -size_t size_
        -size_t cap_
        +pushBack(v)
        +emplaceBack(args) T&
        +popBack()
        +insertAt(idx, v)
        +removeAt(idx)
        +removeIf(pred) size_t
        +reverse()
        +shrinkToFit()
        +operator[](i) T&
        +size() size_t
    }
    class DoublyLinkedList~T~ {
        -Node* head_
        -Node* tail_
        -size_t size_
        +pushFront(v)
        +pushBack(v)
        +popFront() optional~T~
        +popBack() optional~T~
        +insertAt(idx, v) bool
        +removeAt(idx) optional~T~
        +move(from, to) bool
        +nodeAt(idx) Node*
        +indexOf(v) int
        +findIf(pred, cmp*) int
        +forEach(fn)
        +reverseForEach(fn)
        +reverse()
    }
    class LinkedQueue~T~ {
        -Node* head_
        -Node* tail_
        -size_t size_
        +enqueue(v)
        +dequeue() optional~T~
        +front() T&
        +back() T&
        +forEach(fn)
    }
    class CircularQueue~T~ {
        -T* buf_
        -size_t cap_, head_, tail_, size_
        +enqueue(v) bool
        +dequeue() optional~T~
        +front() T&
        +full() bool
        +headIndex() size_t
        +tailIndex() size_t
    }
    class Stack~T~ {
        -T* data_
        -size_t size_, cap_
        +push(v)
        +pop() optional~T~
        +top() T&
        +reserve(n)
        +shrinkToFit()
    }
    class PriorityQueue~T,Compare,KeyOf~ {
        -ArrayList~T~ heap_
        -Compare cmp_
        -long long comparisons_, swaps_
        +push(v)
        +pop() optional~T~
        +top() T&
        +updateAt(idx, v) bool
        +removeAt(idx) optional~T~
        +indexIf(pred) int
        +build(items)
        +isValidHeap() bool
    }
    class HashMap~K,V,Hash~ {
        -ArrayList~Entry*~ buckets_
        -size_t size_, bucketCount_
        +insert(k, v) bool
        +insertOrAssign(k, v) bool
        +find(k) V*
        +remove(k) bool
        +rehash(n)
        +loadFactor() double
        +maxChainLength() size_t
    }
    class Bitmap {
        -size_t nbits_
        -vector~uint64_t~ words_
        +test(i) bool
        +set(i, v)
        +count() size_t
        +firstClear() int
        +allSet() bool
        +toBytes() vector~uint8_t~
        +fromBytes(bytes, nbits) bool
        +toBase64() string
    }
    class MerkleTree {
        -vector~vector~Hash~~ levels_
        +build(leaves, tracer*)
        +root() Hash
        +proof(idx) vector~Hash~
        +verifyProof(idx, n, leaf, proof, root) bool$
        +verifyLeaves(leaves, root) bool$
        +locateCorrupted(expected, actual) vector~size_t~$
    }
    class FileNode {
        +string name
        +string relPath
        +bool isDir
        +uint64_t size
        +int64_t mtime
        +FileNode* parent
        +vector~FileNode*~ children
    }
    class FileTree {
        -vector~unique_ptr~FileNode~~ pool_
        -FileNode* root_
        +addNode(parent, name, isDir, size, mtime) FileNode*
        +findChild(parent, name) FileNode*
        +findPath(relPath) FileNode*
        +removeSubtree(node) bool
        +computeDirSize(node) uint64_t
        +dfsPreorder(tracer*) vector~FileNode*~
        +bfs(tracer*) vector~FileNode*~
        +serialize() string
        +deserialize(json, out, err*) bool$
    }
    class Graph {
        -vector~Vertex~ vertices_
        -HashMap~string,int~ index_
        -int aliveCount_, edgeCount_
        +addVertex(id, label) int
        +removeVertex(id) bool
        +addEdge(from, to, w) bool
        +setEdgeWeight(from, to, w) bool
        +bfs(start, tracer*) vector~int~
        +dfs(start, tracer*) vector~int~
        +dijkstra(src, dst, tracer*) ShortestPathResult
        +shortestPath(fromId, toId, tracer*) ShortestPathResult
        +toJson() string
        +fromJson(json) bool
    }
    class Graph::Vertex {
        +string id
        +string label
        +vector~Edge~ adj
        +bool alive
    }
    class Graph::Edge {
        +int to
        +double weight
    }

    FileTree o-- FileNode : pool 持有
    FileNode --> FileNode : parent / children
    Graph o-- Graph::Vertex
    Graph::Vertex o-- Graph::Edge
    PriorityQueue --> ArrayList : 底层数组
    Stack --> ArrayList : 同构动态数组（独立实现）
    HashMap --> ArrayList : 桶数组
    MerkleTree --> Bitmap : 无直接依赖
```

## 2. 算法与事件（nx_core）

```mermaid
classDiagram
    class SortStats {
        +string algorithm
        +size_t n
        +long long comparisons
        +long long moves
        +double elapsedMs
    }
    class SearchStats {
        +string algorithm
        +long long comparisons
        +int index
        +double elapsedMs
    }
    class Event {
        +Cat cat
        +string op
        +int a
        +int b
        +long long x
        +long long y
        +string text
    }
    class EventBus {
        +instance() EventBus&$
        +setSink(sink)
        +setCategoryEnabled(cat, on)
        +setMinIntervalMs(ms)
        +publish(e)
    }
    class Tracer {
        <<interface>>
        +onEvent(e)*
    }
    class MemoryTracer {
        -vector~Event~ events_
        +onEvent(e)
        +events() vector~Event~
    }
    class SortAlgorithms {
        <<module algorithms/sort.hpp>>
        +insertionSort(seq, less, tracer*) SortStats$
        +quickSort(seq, less, tracer*) SortStats$
        +mergeSort(seq, less, tracer*) SortStats$
        +adaptiveSort(seq, less, needStable, tracer*) SortStats$
        +chooseSort(n, needStable, nearlySorted) SortKind$
    }
    class SearchAlgorithms {
        <<module algorithms/search.hpp>>
        +linearSearch(seq, key, less, tracer*) SearchStats$
        +binarySearch(seq, key, less, tracer*) SearchStats$
        +lowerBound(seq, key, less, tracer*) SearchStats$
    }
    Tracer <|-- MemoryTracer
    SortAlgorithms ..> Tracer : 可选记录
    SortAlgorithms ..> EventBus : 节流上报
    SearchAlgorithms ..> Tracer
    MemoryTracer o-- Event
```

## 3. 协议、网络与存储（nx_engine）

```mermaid
classDiagram
    class TransferNode {
        -NodeConfig cfg_
        -Database db_
        -Identity identity_
        -PeerServer server_
        -DiscoveryService discovery_
        -Graph graph_
        -DoublyLinkedList~QString~ recentPeers_
        -QHash~PeerConnection*,PeerSession~ peerSessions_
        -QHash~QString,PeerConnection*~ readyPeers_
        -HashMap~string,DeviceEntry~ deviceMap_
        -QHash~QString,Task~ tasks_
        -HashMap~string,string~ fileToTask_
        -QHash~QString,QStringList~ transferTasks_
        -DoublyLinkedList~HistoryRecord~ historyList_
        -PriorityQueue~PendingRef,SchedCmp,SchedKey~ pendingHeap_
        -LinkedQueue~QString~ readyQueue_
        -QSet~QString~ activeSendTasks_
        +start(cfg, err*) bool
        +shutdown()
        +connectTo(host, port, expId, expFp) bool
        +connectToDevice(deviceId) bool
        +sendFiles(peerId, paths, priority) QStringList
        +sendFolder(peerId, dir, priority) QStringList
        +sendText(peerId, text) bool
        +respondOffer(transferId, accept)
        +respondText(requestId, accept)
        +confirmPairing(peerId, accept)
        +pauseTask(id) bool
        +resumeTask(id) bool
        +cancelTask(id) bool
        +setTaskPriority(id, p) bool
        +tasks() QList~TaskInfo~
        +history(limit) QList~HistoryRecord~
        +taskBitmap(id) optional~Bitmap~
        +isOnline(id) bool
        +isDiscovered(id) bool
        +isTrusted(id) bool
    }
    class PeerSession {
        +PeerConnection* conn
        +QString deviceId, name, os, fingerprint, address
        +quint16 port
        +bool outgoing, ready, trusted, pairResolved
        +bool localPairAccepted, peerConfirmed
        +QString pairingCode
        +qint64 connectedAt
    }
    class Task {
        +QString taskId, transferId, fileId, peerId, peerName
        +Direction direction
        +QString fileName, relPath, localPath, tempPath
        +qint64 size, mtime
        +int chunkSize, totalChunks
        +Bitmap bitmap
        +vector~Sha256~ chunkHashes
        +QString sha256, merkleRoot
        +TaskState state
        +int priority
        +qint64 bytesDone, createdAt, updatedAt, startedAt, finishedAt
        +QHash~quint32,qint64~ inFlight
        +QHash~quint32,int~ chunkAttempts
        +int scanCursor, verifyFailures
        +double speedBps
    }
    class PeerConnection {
        -QSslSocket* socket_
        -QByteArray buffer_
        -State state_
        -qint64 bytesSent_, bytesReceived_, lastRttMs_
        +connectToHost(host, port, cfg)
        +adoptSocket(socket)
        +sendMessage(type, body)
        +sendChunk(header, data)
        +sendByeAndClose()
        +flushAndClose()
        +abort()
    }
    class PeerServer {
        -SslTcpServer* server_
        +start(port, cfg, err*) bool
        +stop()
        +port() quint16
    }
    class SslTcpServer {
        -QSslConfiguration cfg_
        #incomingConnection(handle)
    }
    class DiscoveryService {
        -QUdpSocket* socket_
        -QTimer* timer_
        -DeviceAnnouncement self_
        +start(listenPort, err*) bool
        +announceNow()
        +sendAnnouncementTo(addr, port)
        +parsePacket(data, out, isBye) bool$
    }
    class Identity {
        -QSslCertificate cert_
        -QSslKey key_
        -QString fingerprint_
        +loadOrCreate(dir, id, name, err*) bool
        +serverConfiguration() QSslConfiguration
        +clientConfiguration() QSslConfiguration
        +fingerprintOf(cert) QString$
    }
    class Database {
        -QString connName_
        +open(path, err*) bool
        +upsertDevice(rec)
        +devices() QList~DeviceRecord~
        +saveTransfer(rec) / transfer(id) / transferByFileId(id)
        +addHistory(rec) / history(limit) / clearHistory()
        +indexFile(rec) / findByHash(sha) / fileIndex()
        +addText(rec) / texts(limit)
        +setting(key, def) / setSetting(key, value)
    }
    class Protocol {
        <<module protocol/message>>
        +encodeFrame(type, payload)$ vector~uint8_t~
        +decodeFrame(data, len, type&, payload&, err*) long long$
        +encodeChunkPayload(header, data, len)$ vector~uint8_t~
        +decodeChunkHeader(payload, len, out&) bool$
        +newUuid() / bytesToUuid() / uuidToBytes()$
    }
    class Verify {
        <<module engine/verify>>
        +verifyAssembledFile(path, size, chunkSize, sha256, leaves)$ VerifyResult
    }

    TransferNode o-- Task
    TransferNode o-- PeerSession
    TransferNode *-- PeerServer
    TransferNode *-- DiscoveryService
    TransferNode *-- Identity
    TransferNode *-- Database
    TransferNode o-- Graph
    TransferNode o-- Bitmap : 任务位图
    TransferNode ..> Protocol : 编解码
    TransferNode ..> Verify : 线程池校验
    PeerSession --> PeerConnection
    PeerServer --> SslTcpServer
    PeerServer --> PeerConnection : 创建
    PeerConnection ..> Protocol
    Identity ..> PeerConnection : TLS 配置
    Task o-- Bitmap
    Task o-- MerkleTree : 叶子 / 根
```

## 4. 应用层与可视化（nx_app）

```mermaid
classDiagram
    class AppController {
        -unique_ptr~TransferNode~ node_
        -ArrayList~HistoryRecord~ historyCache_
        -HashMap~string,int~ historyShaIndex_
        -HashMap~string,int~ historyNameIndex_
        -Stack~QString~ backStack_, forwardStack_
        -QVariantList devices_, tasks_, historyView_, texts_, logs_, browseEntries_
        +startNode(dataDir) bool
        +connectToDevice(id) / connectManual(host, port)
        +sendFiles(peerId, urls) bool
        +sendFolder(peerId, url) bool
        +sendText(peerId, text) bool
        +acceptOffer/rejectOffer, acceptText/rejectText, acceptPairing/rejectPairing
        +pauseTask/resumeTask/cancelTask/setTaskPriority
        +setHistoryQuery/Filter/SortField/SortAlgo/SortAsc/SearchMode
        +browseOpen/Up/Back/Forward/Home
        +openLocalFile/Folder, copyToClipboard, deleteFile
    }
    class VizController {
        -TransferNode* node_
        -deque~Event~ pending_
        -QVariantList liveEvents_
        +sortTrace(algo, values) QVariantMap
        +searchTrace(algo, values, target) QVariantMap
        +scheduleTrace(priorities, waits) QVariantMap
        +listTrace(ops) QVariantMap
        +stackTrace(values, pops) QVariantMap
        +queueTrace(values, pops) QVariantMap
        +treeTrace(mode) QVariantMap
        +merkleTrace(n) QVariantMap
        +graphSnapshot() / graphTrace(from, to) QVariantMap
        +bitmapSnapshot(taskId) QVariantMap
        +complexityTable() QVariantList
    }
    class ThemeController {
        -QString mode_
        +colors() QVariantMap
        +toggle()
    }
    AppController --> TransferNode : 拥有
    AppController ..> SortAlgorithms : 历史排序
    AppController ..> SearchAlgorithms : 历史查找
    AppController o-- Bitmap : 不直接持有（经 TransferNode::taskBitmap）
    VizController --> TransferNode : 只读 + 快照
    VizController ..> EventBus : 订阅
    VizController ..> SortAlgorithms : Tracer 回放
    VizController ..> PriorityQueue : 调度模拟
    VizController ..> Graph : Dijkstra 事件
```

## 5. 任务状态机

```mermaid
stateDiagram-v2
    [*] --> Queued: 接收任务创建 / 重入队
    [*] --> Preparing: 发送任务创建
    Preparing --> WaitingAccept: onPrepFinished（哈希就绪）
    Preparing --> Failed: 源文件不可读 / 准备期间被修改
    WaitingAccept --> Queued: OFFER_RESPONSE 接受（含对端位图）
    WaitingAccept --> Failed: 对方拒绝 / 通知失败
    Queued --> Transferring: 调度器分配并发槽位
    Transferring --> Verifying: 发送端全部确认 / 接收端全部置位
    Verifying --> Completed: 整文件校验通过并合并
    Verifying --> Transferring: 损坏分块定位 → REQUEST_CHUNKS
    Verifying --> Failed: 校验失败（重试耗尽）
    Transferring --> Paused: 用户暂停 / 对端暂停 / 连接中断
    Queued --> Paused: 连接中断
    Verifying --> Paused: 连接中断
    Paused --> Transferring: 恢复 / 续传
    Paused --> Queued: 发送端重新入队
    Paused --> Preparing: 未准备完成时恢复
    Transferring --> Cancelled: 用户 / 对端取消
    Transferring --> Failed: 超时重试耗尽 / 源文件变化 / IO 错误
    Completed --> [*]
    Failed --> [*]
    Cancelled --> [*]
```

## 6. 连接与会话状态机

```mermaid
stateDiagram-v2
    [*] --> Handshaking: connectToHostEncrypted / startServerEncryption
    Handshaking --> Handshaked: encrypted()（记录对端证书指纹）
    Handshaking --> Closed: 握手失败 / 超时
    Handshaked --> Ready: 已信任（HELLO/HELLO_ACK）或配对完成（PAIR_*）
    Handshaked --> Closed: 版本/指纹不符 / 20s 未完成认证 / 非法业务消息
    Ready --> Closed: 断开 / Bye / 心跳超时 / 协议错误
    Closed --> [*]
```

## 7. 模块依赖图

```mermaid
flowchart LR
    ui[UI: QML + main.cpp] --> app[Application: AppController / VizController / ThemeController]
    cli[CLI] --> engine
    app --> engine[Engine: TransferNode / verify]
    app --> algo[Algorithms: sort / search]
    app --> ds[DataStructures]
    engine --> net[Network: Discovery / PeerServer / PeerConnection]
    engine --> sec[Security: Identity / TLS]
    engine --> sto[Storage: Database]
    engine --> proto[Protocol: message]
    engine --> algo
    engine --> ds
    net --> proto
    net --> sec
    proto --> core[Core: events / crypto / json]
    sec --> core
    sto --> qt[(Qt SQL / SQLite)]
    ds --> core
    algo --> core
    engine --> core
```
