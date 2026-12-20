/*
 * Copyright 2018-2025 ObjectBox Ltd. All rights reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <chrono>

#include "objectbox-sync.h"
#include "objectbox.hpp"

static_assert(OBX_VERSION_MAJOR == 6 && OBX_VERSION_MINOR == 0 && OBX_VERSION_PATCH == 0,  // NOLINT
              "Versions of objectbox.h and objectbox-sync.hpp files do not match, please update");

namespace obx {

/// Credentials for logging into a Sync Server that are passed to SyncClient.
/// Typically created using a factory method, e.g. `SyncCredentials::none()` or `SyncCredentials::jwtIdToken(...)`.
class SyncCredentials {
    friend SyncBuilder;
    friend SyncClient;
    friend SyncServer;
    OBXSyncCredentialsType type_;
    std::vector<uint8_t> data_;
    std::string username_;
    std::string password_;

public:
    SyncCredentials(OBXSyncCredentialsType type, std::vector<uint8_t>&& data) : type_(type), data_(std::move(data)) {}

    SyncCredentials(OBXSyncCredentialsType type, const std::string& data) : type_(type), data_(data.size()) {
        static_assert(sizeof(data_[0]) == sizeof(data[0]), "Can't directly copy std::string to std::vector<uint8_t>");
        if (!data.empty()) memcpy(data_.data(), data.data(), data.size() * sizeof(data[0]));
    }

    SyncCredentials(OBXSyncCredentialsType type, const std::string& username, const std::string& password)
        : type_(type), username_(username), password_(password) {}

    /// Only available if initialized with byte data (not username/password).
    const uint8_t* data() const { return data_.data(); }

    /// Only available if initialized with byte data (not username/password).
    size_t dataSize() const { return data_.size(); }

    static SyncCredentials none() {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_NONE, std::vector<uint8_t>{});
    }

    static SyncCredentials sharedSecret(std::vector<uint8_t>&& data) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_SHARED_SECRET, std::move(data));
    }

    static SyncCredentials sharedSecret(const std::string& str) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_SHARED_SECRET, str);
    }

    static SyncCredentials googleAuth(const std::string& str) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_GOOGLE_AUTH, str);
    }

    static SyncCredentials obxAdminUser(const std::string& username, const std::string& password) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_OBX_ADMIN_USER, username, password);
    }

    static SyncCredentials userPassword(const std::string& username, const std::string& password) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_USER_PASSWORD, username, password);
    }

    static SyncCredentials jwtIdToken(const std::string& token) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_JWT_ID, token);
    }

    static SyncCredentials jwtAccessToken(const std::string& token) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_JWT_ACCESS, token);
    }

    static SyncCredentials jwtRefreshToken(const std::string& token) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_JWT_REFRESH, token);
    }

    static SyncCredentials jwtCustomToken(const std::string& token) {
        return SyncCredentials(OBXSyncCredentialsType::OBXSyncCredentialsType_JWT_CUSTOM, token);
    }
};

/// Listens to login events on a sync client.
class SyncClientLoginListener {
public:
    virtual ~SyncClientLoginListener() = default;

    /// Called on a successful login.
    /// At this point the connection to the sync destination was established and
    /// entered an operational state, in which data can be sent both ways.
    virtual void loggedIn() noexcept = 0;

    /// Called on a login failure with a `result` code specifying the issue.
    virtual void loginFailed(OBXSyncCode) noexcept = 0;
};

/// Listens to sync client connection events.
class SyncClientConnectionListener {
public:
    virtual ~SyncClientConnectionListener() = default;

    /// Called when connection is established (on first connect or after a reconnection).
    virtual void connected() noexcept = 0;

    /// Called when the client is disconnected from the sync server, e.g. due to a network error.
    /// Depending on the configuration, the sync client typically tries to reconnect automatically, triggering
    /// `connected()` when successful.
    virtual void disconnected() noexcept = 0;
};

/// Listens to sync complete event on a sync client.
class SyncClientCompletionListener {
public:
    virtual ~SyncClientCompletionListener() = default;

    /// Called each time a sync completes, in the sense that the client has caught up with the current server state.
    /// Or in other words, when the client is "up-to-date".
    virtual void updatesCompleted() noexcept = 0;
};

/// Listens to sync error event on a sync client.
class SyncClientErrorListener {
public:
    virtual ~SyncClientErrorListener() = default;

    /// Called when the client detects a sync error.
    /// @param error - indicates the error event that occurred.
    virtual void errorOccurred(OBXSyncError error) noexcept = 0;
};

/// Listens to sync time information events on a sync client.
class SyncClientTimeListener {
public:
    using TimePoint = std::chrono::time_point<std::chrono::system_clock, std::chrono::nanoseconds>;

    virtual ~SyncClientTimeListener() = default;

    /// Called when a server time information is received on the client.
    /// @param time - current server timestamp since Unix epoch
    virtual void serverTime(TimePoint time) noexcept = 0;
};

/// A collection of changes made to one entity type during a sync transaction. Delivered via SyncClientChangeListener.
/// IDs of changed objects are available via `puts` and those of removed objects via `removals`.
struct SyncChange {
    obx_schema_id entityId = 0;
    std::vector<obx_id> puts;
    std::vector<obx_id> removals;
};

/// Notifies of fine granular changes on the object level happening during sync.
/// @note this may affect performance. Use SyncClientCompletionListener for the general synchronization-finished check.
class SyncChangeListener {
public:
    virtual ~SyncChangeListener() = default;

    /// Called each time when data `changes` from sync were applied locally.
    virtual void changed(const std::vector<SyncChange>& changes) noexcept = 0;

private:
    friend SyncClient;
    friend SyncServer;

    void changed(const OBX_sync_change_array* cChanges) noexcept {
        std::vector<SyncChange> changes(cChanges->count);

        for (size_t i = 0; i < cChanges->count; i++) {
            const OBX_sync_change& cChange = cChanges->list[i];
            SyncChange& change = changes[i];
            change.entityId = cChange.entity_id;
            copyIdVector(cChange.puts, change.puts);
            copyIdVector(cChange.removals, change.removals);
        }

        changed(changes);
    }

    void copyIdVector(const OBX_id_array* in, std::vector<obx_id>& out) {
        if (in) {
            out.resize(in->count);
            memcpy(out.data(), in->ids, sizeof(out[0]) * out.size());
        } else {
            out.clear();
        }
    }
};

/// Listens to all possible sync events. See each base abstract class for detailed information.
class SyncClientListener : public SyncClientLoginListener,
                           public SyncClientCompletionListener,
                           public SyncClientConnectionListener,
                           public SyncChangeListener,
                           public SyncClientTimeListener,
                           public SyncClientErrorListener {};

class SyncObjectsMessageListener {
public:
    virtual ~SyncObjectsMessageListener() = default;

    // TODO do we want to transform to a more c++ friendly representation, like in other listeners?
    virtual void received(const OBX_sync_msg_objects* cObjects) noexcept = 0;
};

/// Start here to prepare an 'objects message'. You must add at least one object and then you can send the message
/// using SyncClient::send() or SyncServer::send().
class SyncObjectsMessageBuilder {
    friend SyncClient;
    friend SyncServer;

    OBX_sync_msg_objects_builder* cBuilder_;

    OBX_sync_msg_objects_builder* release() {
        OBX_VERIFY_STATE(cBuilder_);
        OBX_sync_msg_objects_builder* result = cBuilder_;
        cBuilder_ = nullptr;
        return result;
    }

public:
    SyncObjectsMessageBuilder() : SyncObjectsMessageBuilder(nullptr, 0) {}

    /// @param topic - application-specific message qualifier
    explicit SyncObjectsMessageBuilder(const std::string& topic)
        : SyncObjectsMessageBuilder(topic.c_str(), topic.size()) {}

    /// @param topic - application-specific message qualifier (may be NULL), usually a string but can also be binary
    explicit SyncObjectsMessageBuilder(const void* topic, size_t topicSize)
        : cBuilder_(obx_sync_msg_objects_builder(topic, topicSize)) {}

    SyncObjectsMessageBuilder(SyncObjectsMessageBuilder&& source) noexcept : cBuilder_(source.cBuilder_) {
        source.cBuilder_ = nullptr;
    }

    /// Can't be copied, single owner of C resources is required (to avoid double-free during destruction)
    SyncObjectsMessageBuilder(const SyncObjectsMessageBuilder&) = delete;

    virtual ~SyncObjectsMessageBuilder() {
        if (cBuilder_) obx_sync_msg_objects_builder_discard(cBuilder_);
    }

    /// Adds an object to the given message (builder).
    /// @param id an optional (pass 0 if you don't need it) value that the application can use to identify the object
    void add(OBXSyncObjectType type, const void* data, size_t size, uint64_t id = 0) {
        internal::checkErrOrThrow(obx_sync_msg_objects_builder_add(cBuilder_, type, data, size, id));
    }

    /// Adds a string object to the given message (builder).
    /// @param id an optional (pass 0 if you don't need it) value that the application can use to identify the object
    void add(const std::string& object, uint64_t id = 0) {
        add(OBXSyncObjectType_String, object.c_str(), object.size(), id);
    }
};

/// Configuration for a peer-to-peer mesh sync. Build it, register at least one network, then attach it to a
/// sync client via SyncBuilder::mesh(). Wraps OBX_mesh_options.
class MeshOptions {
    friend class SyncBuilder;

    OBX_mesh_options* cOpt_;

    OBX_mesh_options* release() {
        OBX_VERIFY_STATE(cOpt_);
        OBX_mesh_options* result = cOpt_;
        cOpt_ = nullptr;
        return result;
    }

public:
    /// Creates mesh options for the given mesh network identifier (required); nodes with different IDs ignore each
    /// other. Register at least one network via registerNetwork() before attaching via SyncBuilder::mesh().
    explicit MeshOptions(const std::string& meshId) : cOpt_(obx_mesh_opt(meshId.c_str())) {
        internal::checkPtrOrThrow(cOpt_, "Could not create mesh options");
    }

    MeshOptions(MeshOptions&& source) noexcept : cOpt_(source.cOpt_) { source.cOpt_ = nullptr; }

    /// Can't be copied, single owner of C resources is required (to avoid double-free during destruction)
    MeshOptions(const MeshOptions&) = delete;

    virtual ~MeshOptions() {
        if (cOpt_) obx_mesh_opt_free(cOpt_);
    }

    /// Registers a mesh network (transport) implementation; networks are platform-specific (e.g. Android Nearby)
    /// and created natively (typically by an ObjectBox platform SDK).
    /// @param cppMeshNetworkSharedPtr a pointer to a std::shared_ptr<objectbox::sync::MeshNetworkInterface>;
    ///        the shared_ptr is copied internally (the caller keeps ownership of its own shared_ptr).
    MeshOptions& registerNetwork(void* cppMeshNetworkSharedPtr) {
        internal::checkErrOrThrow(obx_mesh_opt_network_internal(cOpt_, cppMeshNetworkSharedPtr));
        return *this;
    }

    /// Sets the max number of simultaneous connections a peer can have to other peers (default: 3).
    /// The default of 3 already provides mesh resilience through alternative paths.
    /// 4 may give better fault tolerance, but at the cost of more radio activity (check if connections are stable).
    /// Values above 4 are not recommended, as this causes more overhead without improving mesh quality significantly.
    /// 2 is typically not recommended, unless you run into radio limitations with 3 connections on your devices.
    /// 1 would be a rare special case if you only want to create pairs, not a mesh.
    MeshOptions& maxConnectionCount(size_t count) {
        internal::checkErrOrThrow(obx_mesh_opt_max_connection_count(cOpt_, count));
        return *this;
    }

    /// Sets the backoff time in milliseconds before retrying a failed connection (default: 10000).
    MeshOptions& backoffMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_backoff_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the backoff time in milliseconds between peer evictions (default: 30000).
    /// When a newcomer requests a connection but we are full, we may evict one existing peer to make room
    /// (e.g. if the newcomer has no connections yet, or would connect more peers within 2 hops).
    /// This backoff prevents frequent evictions: after evicting, we wait this long before evicting again.
    MeshOptions& evictionBackoffMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_eviction_backoff_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the seed for the random engine; 0 means use the current time (default: 0).
    MeshOptions& randomSeed(int64_t seed) {
        internal::checkErrOrThrow(obx_mesh_opt_random_seed(cOpt_, seed));
        return *this;
    }

    /// Sets the timeout in milliseconds for a TX request from a peer before retrying from another (default: 5000).
    MeshOptions& requestTimeoutMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_request_timeout_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the delay in milliseconds before advertising starts after the mesh sync starts (default: 2000).
    /// Discovery always starts immediately; advertising is delayed to "stretch out" radio activity.
    /// Google Nearby tends to be error-prone when doing "everything at once", so spreading helps.
    MeshOptions& advertisingDelayMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_advertising_delay_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the base delay in milliseconds before retrying advertising after a network failed to start it
    /// (default: 5000). A network may fail to start advertising (e.g. missing permissions); advertising is then
    /// retried with exponential backoff (doubling up to advertisingRetryMaxMillis()) because permissions may be
    /// granted later at runtime. Must be positive.
    MeshOptions& advertisingRetryMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_advertising_retry_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the upper bound in milliseconds for the advertising retry backoff (default: 60000).
    /// Must be >= the base delay set via advertisingRetryMillis().
    MeshOptions& advertisingRetryMaxMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_advertising_retry_max_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the minimum delay in milliseconds between two outgoing connection attempts (default: 1000).
    /// Also applied after starting discovery and after starting advertising, so the first connection attempt
    /// is delayed too. Used to "stretch out" connecting instead of firing all connection requests at once.
    MeshOptions& connectDelayMillis(int32_t millis) {
        internal::checkErrOrThrow(obx_mesh_opt_connect_delay_millis(cOpt_, millis));
        return *this;
    }

    /// Sets the duration in seconds of the initial discovery phase (default: 30; 0 means never stop by time).
    /// Typically longer than the standard duration to give a fresh node a better chance to find peers.
    MeshOptions& initialDiscoveryDurationSeconds(int32_t seconds) {
        internal::checkErrOrThrow(obx_mesh_opt_initial_discovery_duration_seconds(cOpt_, seconds));
        return *this;
    }

    /// Sets the duration in seconds of a standard (non-initial) discovery phase (default: 15; 0 means never stop).
    /// After this time (or once fully connected), discovery is stopped to reduce radio contention.
    MeshOptions& discoveryDurationSeconds(int32_t seconds) {
        internal::checkErrOrThrow(obx_mesh_opt_discovery_duration_seconds(cOpt_, seconds));
        return *this;
    }

    /// Sets the pause in seconds between two discovery phases (default: 45).
    /// After discovery is stopped, we wait this long before starting the next phase (unless still fully connected).
    MeshOptions& discoveryPauseSeconds(int32_t seconds) {
        internal::checkErrOrThrow(obx_mesh_opt_discovery_pause_seconds(cOpt_, seconds));
        return *this;
    }

    /// Sets the random +/- jitter in seconds applied to the discovery pause (default: 15; must be <= pause).
    /// De-synchronizes multiple devices (avoids lock-step discovery phases across nodes). 0 disables jitter.
    MeshOptions& discoveryPauseJitterSeconds(int32_t seconds) {
        internal::checkErrOrThrow(obx_mesh_opt_discovery_pause_jitter_seconds(cOpt_, seconds));
        return *this;
    }

    /// Sets the soft cap in KB for the total TX log payload batched into a single TxLogData message (default: 100).
    /// When a peer requests multiple TX logs, we add logs until adding the next one would exceed this limit.
    /// The default is kept moderate so a single message stays acceptable even on a slow Bluetooth fallback connection
    /// (e.g. ~1 Mbps: 100 KB ~ 0.8s of transfer). A single TX log larger than this is still sent on its own.
    MeshOptions& txLogBatchSizeKb(int32_t sizeKb) {
        internal::checkErrOrThrow(obx_mesh_opt_tx_log_batch_size_kb(cOpt_, sizeKb));
        return *this;
    }

    /// Sets the max number of TX logs to batch into a single TxLogData message (default: 1000).
    /// Must be in the range (0, 100000] (the latter being the hard upper limit).
    MeshOptions& txLogBatchMaxCount(int32_t count) {
        internal::checkErrOrThrow(obx_mesh_opt_tx_log_batch_max_count(cOpt_, count));
        return *this;
    }

    /// Sets the maximum age in seconds of TX logs kept in the local mesh cache (default: 8 hours).
    MeshOptions& txLogMaxAgeSeconds(int64_t seconds) {
        internal::checkErrOrThrow(obx_mesh_opt_tx_log_max_age_seconds(cOpt_, seconds));
        return *this;
    }

    /// Sets how this node handles the census requests of other nodes (default: OBXMeshCensusMode_On), e.g. to not
    /// reveal its diagnostics to the mesh; see obx_mesh_opt_census_mode().
    MeshOptions& censusMode(OBXMeshCensusMode mode) {
        internal::checkErrOrThrow(obx_mesh_opt_census_mode(cOpt_, mode));
        return *this;
    }
};

/// Listens to a census of the mesh (see Mesh::requestCensus()).
class MeshCensusListener {
public:
    virtual ~MeshCensusListener() = default;

    /// Called whenever new reports of the census arrived, with the census so far as a JSON object: all reports
    /// received so far and the nodes known, but not reporting; see OBX_mesh_census_listener.
    /// Called by the mesh sync thread; return quickly, as it is blocked meanwhile.
    /// Do not close the SyncClient or its Store here: closing waits for the mesh sync thread to end (this very thread).
    virtual void censusUpdated(const std::string& censusJson) noexcept = 0;
};

/// A running peer-to-peer mesh sync attached to a SyncClient (via SyncBuilder::mesh()).
/// This is a non-owning, lightweight view obtained from SyncClient::mesh(); it is valid while the client is open.
class Mesh {
    OBX_mesh* cMesh_;

public:
    explicit Mesh(OBX_mesh* cMesh) : cMesh_(cMesh) {}

    /// Whether a mesh sync is actually attached to the sync client (false if none was configured).
    bool isAttached() const { return cMesh_ != nullptr; }

    /// The current mesh sync state.
    OBXMeshState state() const { return obx_mesh_state(cMesh_); }

    /// A human-readable string for the current mesh sync state (e.g. "Discovering").
    const char* stateString() const { return obx_mesh_state_string(cMesh_); }

    /// The number of currently connected peers.
    size_t connectedPeerCount() const { return obx_mesh_connected_peer_count(cMesh_); }

    /// Requests an immediate retry of the network radios: advertising (bypassing the current retry backoff) and
    /// discovery (restarting the current phase). Call this when conditions that may have prevented the radios from
    /// starting have changed, e.g. the user just granted the required permissions. Thread-safe; the actual retry
    /// happens on the mesh sync thread shortly after.
    void retryNetworks() { internal::checkErrOrThrow(obx_mesh_retry_networks(cMesh_)); }

    /// Diagnostic data of this mesh node as JSON, e.g. to find separated groups of nodes (meant for diagnostics only;
    /// the JSON structure may change); see obx_mesh_diagnostics_json().
    std::string diagnosticsJson() const {
        const char* json = obx_mesh_diagnostics_json(cMesh_);
        internal::checkPtrOrThrow(json, "Can not get mesh diagnostics");
        return json;
    }

    /// Starts a census: asks all reachable mesh nodes for their diagnostics, which diagnosticsJson() lists once they
    /// arrive (partial results possible); see obx_mesh_request_census().
    /// @param listener optional: called whenever new reports arrived, with the census so far as JSON (by the mesh
    ///        sync thread). It replaces the listener of the previous call (nullptr: none).
    ///        It is not owned (this Mesh is only a view): keep it alive until the SyncClient is closed, also after
    ///        removing or replacing it, as a call may still be in progress on the mesh sync thread.
    void requestCensus(MeshCensusListener* listener = nullptr) {
        OBX_mesh_census_listener* cListener = nullptr;
        if (listener) {
            cListener = [](const char* censusJson, void* userData) {
                static_cast<MeshCensusListener*>(userData)->censusUpdated(censusJson);
            };
        }
        internal::checkErrOrThrow(obx_mesh_request_census(cMesh_, cListener, listener));
    }

    /// Removes the listener given to requestCensus() (if any); see obx_mesh_census_listener_remove().
    void removeCensusListener() { internal::checkErrOrThrow(obx_mesh_census_listener_remove(cMesh_)); }

    /// Gets a u64 value for the given mesh sync statistics counter (useful for testing and diagnostics).
    uint64_t statsU64(OBXMeshStats counterType) const {
        uint64_t value;
        internal::checkErrOrThrow(obx_mesh_stats_u64(cMesh_, counterType, &value));
        return value;
    }
};

/// Sync client is used to provide ObjectBox Sync client capabilities to your application.
class SyncClient : public Closable {
    Store& store_;
    std::atomic<OBX_sync*> cSync_{nullptr};

    /// Groups all listeners and the mutex that protects access to them. We could have a separate mutex for each
    /// listener but that's probably an overkill.
    struct {
        std::mutex mutex;
        std::shared_ptr<SyncClientLoginListener> login;
        std::shared_ptr<SyncClientCompletionListener> complete;
        std::shared_ptr<SyncClientConnectionListener> connect;
        std::shared_ptr<SyncChangeListener> change;
        std::shared_ptr<SyncClientTimeListener> time;
        std::shared_ptr<SyncClientListener> combined;
        std::shared_ptr<SyncClientErrorListener> error;
        std::shared_ptr<SyncObjectsMessageListener> object;
    } listeners_;

    using Guard = std::lock_guard<std::mutex>;

public:
    /// Creates a sync client associated with the given store and an existing C sync client.
    /// This does not initiate any connection attempts yet: call start() to do so.
    /// @param cSync an initialized sync client. You must NOT call obx_sync_close() yourself anymore.
    SyncClient(Store& store, OBX_sync* cSync) : store_(store), cSync_(cSync) {
        OBX_VERIFY_STATE(obx_has_feature(OBXFeature_Sync));
        OBX_VERIFY_ARGUMENT(cSync);
    }

    /// Can't be moved due to the atomic cSync_ - use shared_ptr instead of SyncClient instances directly.
    SyncClient(SyncClient&& source) = delete;

    /// Can't be copied, single owner of C resources is required (to avoid double-free during destruction)
    SyncClient(const SyncClient&) = delete;

    ~SyncClient() override {
        try {
            closeNonVirtual();
        } catch (...) {
        }
    }

    /// Closes and cleans up all resources used by this sync client.
    /// It can no longer be used afterwards, make a new sync client instead.
    /// Does nothing if this sync client has already been closed.
    void close() override { closeNonVirtual(); }

    /// Returns if this sync client is closed and can no longer be used.
    bool isClosed() override { return cSync_ == nullptr; }

    /// Gets the current sync client state.
    OBXSyncState state() const { return obx_sync_state(cPtr()); }

    /// Gets the protocol version this client uses.
    static uint32_t protocolVersion() { return obx_sync_protocol_version(); }

    /// Returns the protocol version of the server after a connection was established (or attempted), zero otherwise.
    uint32_t serverProtocolVersion() const { return obx_sync_protocol_version_server(cPtr()); }

    /// Configure the (single) authentication credentials used by the client to authenticate against the Sync Server.
    /// To send multiple credentials, call addCredentials() instead.
    /// The accepted OBXSyncCredentials type depends on your sync-server configuration.
    void setCredentials(const SyncCredentials& creds) {
        obx_err err;
        switch (creds.type_) {
            case OBXSyncCredentialsType_OBX_ADMIN_USER:
            case OBXSyncCredentialsType_USER_PASSWORD:
                err = obx_sync_credentials_user_password(cPtr(), creds.type_, creds.username_.c_str(),
                                                         creds.password_.c_str());
                break;
            case OBXSyncCredentialsType_NONE:
            case OBXSyncCredentialsType_SHARED_SECRET:
            case OBXSyncCredentialsType_SHARED_SECRET_SIPPED:
            case OBXSyncCredentialsType_GOOGLE_AUTH:
            default:
                err = obx_sync_credentials(cPtr(), creds.type_, creds.data_.empty() ? nullptr : creds.data_.data(),
                                           creds.data_.size());
        }
        internal::checkErrOrThrow(err);
    }

    /// For authentication with multiple credentials, collect credentials by calling this function multiple times.
    /// When adding the last credentials element, the "complete" flag must be set to true.
    /// When completed, it will "activate" the collected credentials and replace any previously set credentials and
    /// potentially trigger a reconnection/login attempt.
    /// @param creds One of multiple credentials to add.
    /// @param complete set to true when adding the last credentials element to activate the set of credentials
    void addCredentials(const SyncCredentials& creds, bool complete) {
        obx_err err;
        switch (creds.type_) {
            case OBXSyncCredentialsType_OBX_ADMIN_USER:
            case OBXSyncCredentialsType_USER_PASSWORD:
                err = obx_sync_credentials_add_user_password(cPtr(), creds.type_, creds.username_.c_str(),
                                                             creds.password_.c_str(), complete);
                break;
            case OBXSyncCredentialsType_NONE:
            case OBXSyncCredentialsType_SHARED_SECRET:
            case OBXSyncCredentialsType_SHARED_SECRET_SIPPED:
            case OBXSyncCredentialsType_GOOGLE_AUTH:
            default:
                err = obx_sync_credentials_add(cPtr(), creds.type_, creds.data_.empty() ? nullptr : creds.data_.data(),
                                               creds.data_.size(), complete);
        }
        internal::checkErrOrThrow(err);
    }

    /// Adds or replaces a sync filter variable value for the given name to the sync client.
    /// Eventually existing values for the same name are replaced.
    /// Client filter variables can be used in server-side sync filters to filter out objects that do not match the
    /// filter. Filter variables can be set in two states:
    ///  1) Added before login, e.g. before obx_sync_start() or setting credentials (no "apply" activation required).
    ///  2) After a login, updates to sync filter variables are staged and are "pending" until
    ///     obx_sync_filter_variables_apply() is called.
    /// @param name non-NULL name of the filter variable
    /// @param value non-NULL value of the filter variable
    void putFilterVariable(const char* name, const char* value) {
        obx_err err = obx_sync_filter_variables_put(cPtr(), name, value);
        internal::checkErrOrThrow(err);
    }

    /// Adds or replaces a sync filter variable value for the given name to the sync client;
    /// see putFilterVariable(const char*, const char*) for details.
    void putFilterVariable(const std::string& name, const std::string& value) {
        putFilterVariable(name.c_str(), value.c_str());
    }

    /// Removes all previously added sync filter variable values.
    void removeAllFilterVariables() {
        obx_err err = obx_sync_filter_variables_remove_all(cPtr());
        internal::checkErrOrThrow(err);
    }

    /// Removes a previously added sync filter variable value.
    void removeFilterVariable(const char* name) {
        obx_err err = obx_sync_filter_variables_remove(cPtr(), name);
        internal::checkErrOrThrow(err);
    }

    /// Removes a previously added sync filter variable value.
    void removeFilterVariable(const std::string& name) { removeFilterVariable(name.c_str()); }

    /// Applies all pending filter variable updates (from put/remove filter variables calls).
    /// If the client is connected and the variables changed, it reconnects to apply them,
    /// which re-syncs its data according to the new variables (objects not changed are kept).
    /// If the client is not connected, the updated variables will be included in the next login message.
    void applyFilterVariables() {
        obx_err err = obx_sync_filter_variables_apply(cPtr());
        internal::checkErrOrThrow(err);
    }

    /// Triggers a reconnection attempt immediately.
    /// By default, an increasing backoff interval is used for reconnection attempts.
    /// But sometimes the user of this API has additional knowledge and can initiate a reconnection attempt sooner.
    bool triggerReconnect() const { return internal::checkSuccessOrThrow(obx_sync_trigger_reconnect(cPtr())); }

    /// Sets the interval in which the client sends "heartbeat" messages to the server, keeping the connection alive.
    /// To detect disconnects early on the client side, you can also use heartbeats with a smaller interval.
    /// Use with caution, setting a low value (i.e. sending heartbeat very often) may cause an excessive network usage
    /// as well as high server load (when there are many connected clients).
    /// @param interval the default value is between 4 and 5 minutes.
    /// @throws IllegalArgumentException if value is not in the allowed range, e.g. larger than the maximum (1 500 000).
    void setHeartbeatInterval(std::chrono::milliseconds interval) {
        internal::checkErrOrThrow(obx_sync_heartbeat_interval(cPtr(), static_cast<uint64_t>(interval.count())));
    }

    /// Triggers the heartbeat sending immediately.
    void sendHeartbeat() { internal::checkErrOrThrow(obx_sync_send_heartbeat(cPtr())); }

    /// Sends the given 'objects message' from the client to the currently connected server.
    void send(SyncObjectsMessageBuilder&& message) {
        internal::checkErrOrThrow(obx_sync_send_msg_objects(cPtr(), message.release()));
    }

    /// Configures how sync updates are received from the server.
    /// If automatic sync updates are turned off, they will need to be requested manually.
    void setRequestUpdatesMode(OBXRequestUpdatesMode mode) {
        internal::checkErrOrThrow(obx_sync_request_updates_mode(cPtr(), mode));
    }

    /// Configures the maximum number of outgoing TX messages that can be sent without an ACK from the server.
    /// @throws IllegalArgumentException if value is not in the valid range 1-20
    void maxMessagesInFlight(int value) { internal::checkErrOrThrow(obx_sync_max_messages_in_flight(cPtr(), value)); }

    /// Once the sync client is configured, you can "start" it to initiate synchronization.
    /// This method triggers communication in the background and will return immediately.
    /// If the synchronization destination is reachable, this background thread will connect to the server,
    /// log in (authenticate) and, depending on "update request mode", start syncing data.
    /// If the device, network or server is currently offline, connection attempts will be retried later using
    /// increasing backoff intervals.
    /// If you haven't set the credentials in the options during construction, call setCredentials() before start().
    void start() { internal::checkErrOrThrow(obx_sync_start(cPtr())); }

    /// Stops this sync client. Does nothing if it is already stopped.
    void stop() { internal::checkErrOrThrow(obx_sync_stop(cPtr())); }

    /// Request updates since we last synchronized our database.
    /// @param subscribeForFuturePushes to keep sending us future updates as they come in.
    /// @see cancelUpdates() to stop the updates
    bool requestUpdates(bool subscribeForFuturePushes) {
        return internal::checkSuccessOrThrow(obx_sync_updates_request(cPtr(), subscribeForFuturePushes));
    }

    /// Cancel updates from the server so that it will stop sending updates.
    /// @see requestUpdates()
    bool cancelUpdates() { return internal::checkSuccessOrThrow(obx_sync_updates_cancel(cPtr())); }

    /// Experimental. Requests a full sync: brings the database up-to-date in a single transaction, without transmitting
    /// all the history. See obx_sync_full() for details.
    /// @returns true if the request was likely sent; false if it was not sent (e.g. the sync client is not logged in).
    bool requestFullSync() { return internal::checkSuccessOrThrow(obx_sync_full(cPtr())); }

    /// Requests a resync with the server: like a full sync, but keeps local data and only transfers the differences.
    /// Falls back to a full sync if the server does not support resync. See obx_sync_resync() for details.
    /// @returns true if the resync was requested; false if the sync client is not logged in.
    bool requestResync() { return internal::checkSuccessOrThrow(obx_sync_resync(cPtr())); }

    /// Sets the estimated number of objects that differ between the client and the server for resyncs (> 0; 200 by
    /// default). See obx_sync_resync_assumed_changes() for details.
    /// Note: this is an advanced optimization, which users typically do not need to set.
    void setResyncAssumedChanges(uint32_t count) {
        internal::checkErrOrThrow(obx_sync_resync_assumed_changes(cPtr(), count));
    }

    /// Count the number of messages in the outgoing queue, i.e. those waiting to be sent to the server.
    /// Note: This call uses a (read) transaction internally: 1) it's not just a "cheap" return of a single number.
    ///       While this will still be fast, avoid calling this function excessively.
    ///       2) the result follows transaction view semantics, thus it may not always match the actual value.
    /// @return the number of messages in the outgoing queue
    uint64_t outgoingMessageCount(uint64_t limit = 0) const {
        uint64_t result;
        internal::checkErrOrThrow(obx_sync_outgoing_message_count(cPtr(), limit, &result));
        return result;
    }

    // TODO remove c-style listeners to avoid confusion? Users would still be able use them directly through the C-API.

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setConnectListener(OBX_sync_listener_connect* listener, void* listenerArg) {
        obx_sync_listener_connect(cPtr(), listener, listenerArg);
    }

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setDisconnectListener(OBX_sync_listener_disconnect* listener, void* listenerArg) {
        obx_sync_listener_disconnect(cPtr(), listener, listenerArg);
    }

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setLoginListener(OBX_sync_listener_login* listener, void* listenerArg) {
        obx_sync_listener_login(cPtr(), listener, listenerArg);
    }

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setLoginFailureListener(OBX_sync_listener_login_failure* listener, void* listenerArg) {
        obx_sync_listener_login_failure(cPtr(), listener, listenerArg);
    }

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setCompleteListener(OBX_sync_listener_complete* listener, void* listenerArg) {
        obx_sync_listener_complete(cPtr(), listener, listenerArg);
    }

    /// @param listener set NULL to reset
    /// @param listenerArg is a pass-through argument passed to the listener
    void setChangeListener(OBX_sync_listener_change* listener, void* listenerArg) {
        obx_sync_listener_change(cPtr(), listener, listenerArg);
    }

    void setLoginListener(std::shared_ptr<SyncClientLoginListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        removeLoginListener();

        if (listener) {
            listeners_.login = std::move(listener);
            void* listenerPtr = listeners_.login.get();

            obx_sync_listener_login(
                cPtr(), [](void* userData) { static_cast<SyncClientLoginListener*>(userData)->loggedIn(); },
                listenerPtr);
            obx_sync_listener_login_failure(
                cPtr(),
                [](void* userData, OBXSyncCode code) {
                    static_cast<SyncClientLoginListener*>(userData)->loginFailed(code);
                },
                listenerPtr);
        }
    }

    void setCompletionListener(std::shared_ptr<SyncClientCompletionListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        removeCompletionListener();

        if (listener) {
            listeners_.complete = std::move(listener);
            obx_sync_listener_complete(
                cPtr(), [](void* arg) { static_cast<SyncClientCompletionListener*>(arg)->updatesCompleted(); },
                listeners_.complete.get());
        }
    }

    void setConnectionListener(std::shared_ptr<SyncClientConnectionListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        removeConnectionListener();

        if (listener) {
            listeners_.connect = std::move(listener);
            void* listenerPtr = listeners_.connect.get();

            obx_sync_listener_connect(
                cPtr(), [](void* userData) { static_cast<SyncClientConnectionListener*>(userData)->connected(); },
                listenerPtr);
            obx_sync_listener_disconnect(
                cPtr(), [](void* userData) { static_cast<SyncClientConnectionListener*>(userData)->disconnected(); },
                listenerPtr);
        }
    }

    void setTimeListener(std::shared_ptr<SyncClientTimeListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        removeTimeListener();

        if (listener) {
            listeners_.time = std::move(listener);
            obx_sync_listener_server_time(
                cPtr(),
                [](void* arg, int64_t timestampNs) {
                    static_cast<SyncClientTimeListener*>(arg)->serverTime(
                        SyncClientTimeListener::TimePoint(std::chrono::nanoseconds(timestampNs)));
                },
                listeners_.time.get());
        }
    }

    void setChangeListener(std::shared_ptr<SyncChangeListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        removeChangeListener();

        if (listener) {
            listeners_.change = std::move(listener);
            obx_sync_listener_change(
                cPtr(),
                [](void* arg, const OBX_sync_change_array* cChanges) {
                    static_cast<SyncChangeListener*>(arg)->changed(cChanges);
                },
                listeners_.change.get());
        }
    }

    void setErrorListener(std::shared_ptr<SyncClientErrorListener> listener) {
        Guard lock(listeners_.mutex);

        removeErrorListener();

        if (listener) {
            listeners_.error = std::move(listener);
            obx_sync_listener_error(
                cPtr(),
                [](void* arg, OBXSyncError error) { static_cast<SyncClientErrorListener*>(arg)->errorOccurred(error); },
                listeners_.error.get());
        }
    }

    void setListener(std::shared_ptr<SyncClientListener> listener) {
        Guard lock(listeners_.mutex);

        // if it was previously set, unassign in the core before (potentially) destroying the object
        bool forceRemove = listeners_.combined != nullptr;
        removeLoginListener(forceRemove);
        removeCompletionListener(forceRemove);
        removeErrorListener(forceRemove);
        removeConnectionListener(forceRemove);
        removeTimeListener(forceRemove);
        removeChangeListener(forceRemove);
        listeners_.combined.reset();

        if (listener) {
            listeners_.combined = std::move(listener);
            void* listenerPtr = listeners_.combined.get();

            // Note: we need to use a templated forward* method so that the override for the right class is called.
            obx_sync_listener_login(
                cPtr(), [](void* arg) { static_cast<SyncClientListener*>(arg)->loggedIn(); }, listenerPtr);
            obx_sync_listener_login_failure(
                cPtr(), [](void* arg, OBXSyncCode code) { static_cast<SyncClientListener*>(arg)->loginFailed(code); },
                listenerPtr);
            obx_sync_listener_complete(
                cPtr(), [](void* arg) { static_cast<SyncClientListener*>(arg)->updatesCompleted(); }, listenerPtr);
            obx_sync_listener_error(
                cPtr(),
                [](void* arg, OBXSyncError error) { static_cast<SyncClientListener*>(arg)->errorOccurred(error); },
                listenerPtr);
            obx_sync_listener_connect(
                cPtr(), [](void* arg) { static_cast<SyncClientListener*>(arg)->connected(); }, listenerPtr);
            obx_sync_listener_disconnect(
                cPtr(), [](void* arg) { static_cast<SyncClientListener*>(arg)->disconnected(); }, listenerPtr);
            obx_sync_listener_server_time(
                cPtr(),
                [](void* arg, int64_t timestampNs) {
                    static_cast<SyncClientListener*>(arg)->serverTime(
                        SyncClientTimeListener::TimePoint(std::chrono::nanoseconds(timestampNs)));
                },
                listenerPtr);
            obx_sync_listener_change(
                cPtr(),
                [](void* arg, const OBX_sync_change_array* cChanges) {
                    static_cast<SyncClientListener*>(arg)->changed(cChanges);
                },
                listenerPtr);
        }
    }

    void setObjectsMessageListener(std::shared_ptr<SyncObjectsMessageListener> listener) {
        Guard lock(listeners_.mutex);

        // Keep the previous listener (if any) alive so the core may still call it before we finally switch.
        listeners_.object.swap(listener);

        if (listeners_.object) {  // switch if a new listener was given
            obx_sync_listener_msg_objects(
                cPtr(),
                [](void* arg, const OBX_sync_msg_objects* cObjects) {
                    static_cast<SyncObjectsMessageListener*>(arg)->received(cObjects);
                },
                listeners_.object.get());
        } else if (listener) {  // unset the previous listener, if set
            obx_sync_listener_msg_objects(cPtr(), nullptr, nullptr);
        }
    }

    /// Get u64 value for sync statistics.
    uint64_t statsValueU64(OBXSyncStats counterType) {
        uint64_t value;
        internal::checkErrOrThrow(obx_sync_stats_u64(cPtr(), counterType, &value));
        return value;
    }

    /// Returns the peer-to-peer mesh sync attached to this client (configured via SyncBuilder::mesh()).
    /// Check Mesh::isAttached() to verify a mesh sync is actually present.
    Mesh mesh() const { return Mesh(obx_sync_mesh(cPtr())); }

protected:
    OBX_sync* cPtr() const {
        OBX_sync* ptr = cSync_;
        if (ptr == nullptr) throw IllegalStateException("Sync client was already closed");
        return ptr;
    }

    /// Close, but non-virtual to allow calls from constructor/destructor.
    void closeNonVirtual() {
        OBX_sync* ptr = cSync_.exchange(nullptr);
        if (ptr) {
            {
                std::lock_guard<std::mutex> lock(store_.syncClientMutex_);
                store_.syncClient_.reset();
            }
            internal::checkErrOrThrow(obx_sync_close(ptr));
        }
    }

    void removeLoginListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncClientLoginListener> listener = std::move(listeners_.login);
        if (listener || evenIfEmpty) {
            obx_sync_listener_login(cPtr(), nullptr, nullptr);
            obx_sync_listener_login_failure(cPtr(), nullptr, nullptr);
        }
    }

    void removeCompletionListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncClientCompletionListener> listener = std::move(listeners_.complete);
        if (listener || evenIfEmpty) {
            obx_sync_listener_complete(cPtr(), nullptr, nullptr);
            listener.reset();
        }
    }

    void removeErrorListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncClientErrorListener> listener = std::move(listeners_.error);
        if (listener || evenIfEmpty) {
            obx_sync_listener_error(cPtr(), nullptr, nullptr);
            listener.reset();
        }
    }

    void removeConnectionListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncClientConnectionListener> listener = std::move(listeners_.connect);
        if (listener || evenIfEmpty) {
            obx_sync_listener_connect(cPtr(), nullptr, nullptr);
            obx_sync_listener_disconnect(cPtr(), nullptr, nullptr);
            listener.reset();
        }
    }

    void removeTimeListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncClientTimeListener> listener = std::move(listeners_.time);
        if (listener || evenIfEmpty) {
            obx_sync_listener_server_time(cPtr(), nullptr, nullptr);
            listener.reset();
        }
    }

    void removeChangeListener(bool evenIfEmpty = false) {
        std::shared_ptr<SyncChangeListener> listener = std::move(listeners_.change);
        if (listener || evenIfEmpty) {
            obx_sync_listener_change(cPtr(), nullptr, nullptr);
            listener.reset();
        }
    }
};

class SyncBuilder;

/// <a href="https://objectbox.io/sync/">ObjectBox Sync</a> makes data available on other devices.
/// Start building a sync client using client() and connect to a remote server.
class Sync {
public:
    static bool isAvailable() { return obx_has_feature(OBXFeature_Sync); }

    /// Creates a SyncBuilder to configure and build a sync client for the given store.
    /// Use the builder's fluent API to add URLs, certificates, credentials, and flags, then call build().
    /// @param store the store to sync; a store can only have one sync client associated with it.
    /// @return a SyncBuilder instance for configuring the sync client
    static SyncBuilder client(Store& store);

    /// Adopts an existing OBX_sync* sync client, taking ownership of the pointer.
    /// @param cSync an initialized sync client. You must NOT call obx_sync_close() yourself anymore.
    static std::shared_ptr<SyncClient> client(Store& store, OBX_sync* cSync) {
        std::lock_guard<std::mutex> lock(store.syncClientMutex_);
        if (store.syncClient_) throw IllegalStateException("Only one sync client can be active for a store");
        store.syncClient_.reset(new SyncClient(store, cSync));
        return std::static_pointer_cast<SyncClient>(store.syncClient_);
    }
};

/// Builder for creating and configuring a SyncClient.
/// Use Sync::client(store) to obtain a builder, then configure it using the fluent API and call build().
class SyncBuilder {
    friend class Sync;

    Store& store_;
    OBX_sync_options* opt_;
    SyncCredentials creds_{SyncCredentials::none()};
    bool credsSet_ = false;

    explicit SyncBuilder(Store& store) : store_(store), opt_(obx_sync_opt(store.cPtr())) {
        internal::checkPtrOrThrow(opt_, "Could not create sync options");
    }

public:
    /// Can't be copied, single owner of C resources is required (to avoid double-free during destruction)
    SyncBuilder(const SyncBuilder&) = delete;

    SyncBuilder(SyncBuilder&& source) noexcept
        : store_(source.store_), opt_(source.opt_), creds_(std::move(source.creds_)), credsSet_(source.credsSet_) {
        source.opt_ = nullptr;
    }

    ~SyncBuilder() {
        if (opt_) obx_sync_opt_free(opt_);
    }

    /// Adds a server URL; at least one URL must be added before calling build().
    /// Passing multiple URLs allows high availability and load balancing (i.e. using a ObjectBox Sync Server Cluster).
    /// A random URL is selected for each connection attempt.
    SyncBuilder& url(const std::string& url) {
        internal::checkErrOrThrow(obx_sync_opt_add_url(opt_, url.c_str()));
        return *this;
    }

    /// Adds an SSL certificate path.
    /// This allows to pass SSL certificate paths referring to the local file system.
    /// Example use cases are using self-signed certificates in a local development environment and custom CAs.
    SyncBuilder& certificatePath(const std::string& path) {
        internal::checkErrOrThrow(obx_sync_opt_add_cert_path(opt_, path.c_str()));
        return *this;
    }

    /// Sets sync flags to adjust sync behavior; see OBXSyncFlags for available flags.
    /// Combine multiple flags using bitwise OR.
    SyncBuilder& flags(uint32_t flags) {
        internal::checkErrOrThrow(obx_sync_opt_flags(opt_, flags));
        return *this;
    }

    /// Sets the initial estimated number of objects that differ between the client and the server for resyncs
    /// (> 0; 200 by default). See obx_sync_resync_assumed_changes() for details.
    /// Note: this is an advanced optimization, which users typically do not need to set.
    SyncBuilder& resyncAssumedChanges(uint32_t count) {
        internal::checkErrOrThrow(obx_sync_opt_resync_assumed_changes(opt_, count));
        return *this;
    }

    /// Sets credentials to authenticate the client with the server.
    /// Alternatively, you can set credentials on the SyncClient after build().
    SyncBuilder& credentials(const SyncCredentials& creds) {
        creds_ = creds;
        credsSet_ = true;
        return *this;
    }

    /// Attaches a peer-to-peer mesh sync configuration; the mesh sync starts/stops together with the client.
    /// Access the running mesh via SyncClient::mesh() after build().
    /// @note The given mesh options are consumed by this call and must not be used afterwards.
    SyncBuilder& mesh(MeshOptions&& meshOptions) {
        internal::checkErrOrThrow(obx_sync_opt_mesh(opt_, meshOptions.release()));
        return *this;
    }

    /// Builds and returns the configured SyncClient.
    /// This does not initiate any connection attempts yet: call SyncClient::start() to do so.
    /// Before start(), you should configure credentials via credentials() or SyncClient::setCredentials().
    /// @note The builder is consumed by this call and must not be used afterwards.
    /// @throws IllegalStateException if a sync client is already active for the store
    std::shared_ptr<SyncClient> build() {
        OBX_VERIFY_STATE(opt_);
        std::lock_guard<std::mutex> lock(store_.syncClientMutex_);
        if (store_.syncClient_) throw IllegalStateException("Only one sync client can be active for a store");
        OBX_sync* cSync = obx_sync_create(opt_);
        opt_ = nullptr;  // obx_sync_create() always frees the options
        internal::checkPtrOrThrow(cSync, "Could not create sync client");
        store_.syncClient_ = std::make_shared<SyncClient>(store_, cSync);
        if (credsSet_) {
            static_cast<SyncClient*>(store_.syncClient_.get())->setCredentials(creds_);
        }
        return std::static_pointer_cast<SyncClient>(store_.syncClient_);
    }
};

inline SyncBuilder Sync::client(Store& store) { return SyncBuilder(store); }

inline std::shared_ptr<SyncClient> Store::syncClient() {
    std::lock_guard<std::mutex> lock(syncClientMutex_);
    return std::static_pointer_cast<SyncClient>(syncClient_);
}

/// The ObjectBox Sync Server to run within your application (embedded server).
/// Note that you need a special sync edition, which includes the server components. Check https://objectbox.io/sync/.
class SyncServer : public Closable {
    OBX_sync_server* cPtr_;
    std::unique_ptr<Store> store_;

    /// Groups all listeners and the mutex that protects access to them. We could have a separate mutex for each
    /// listener but that's probably an overkill.
    struct {
        std::mutex mutex;
        std::shared_ptr<SyncChangeListener> change;
        std::shared_ptr<SyncObjectsMessageListener> object;
    } listeners_;

    using Guard = std::lock_guard<std::mutex>;

    explicit SyncServer(OBX_sync_server* cSyncServer) : cPtr_(cSyncServer) {
        internal::checkPtrOrThrow(cPtr_, "Could not create SyncServer");
        try {
            OBX_store* cStore = obx_sync_server_store(cPtr_);
            internal::checkPtrOrThrow(cStore, "Could not get SyncServer's store");
            store_.reset(new Store(cStore, false));
        } catch (...) {
            close();
            throw;
        }
    }

public:
    static bool isAvailable() { return obx_has_feature(OBXFeature_SyncServer); }

    /// Prepares an ObjectBox Sync Server to run within your application (embedded server) at the given URI.
    /// This call opens a store with the given options (as Store() does). Get it via store().
    /// The server's store is tied to the server itself and is closed when the server is closed.
    /// Before actually starting the server via start(), you can configure:
    /// - accepted credentials via setCredentials() (always required)
    /// - SSL certificate info via setCertificatePath() (required if you use wss)
    /// \note The model given via store_options is also used to verify the compatibility of the models presented by
    ///       clients.
    ///       E.g. a client with an incompatible model will be rejected during login.
    /// @param storeOptions Options for the server's store. Will be "consumed"; do not use the Options object again.
    /// @param url The URL (following the pattern protocol:://IP:port) the server should listen on.
    ///        Supported \b protocols are "ws" (WebSockets) and "wss" (secure WebSockets).
    ///        To use the latter ("wss"), you must also call obx_sync_server_certificate_path().
    ///        To bind to all available \b interfaces, including those that are available from the "outside", use
    ///        0.0.0.0 as the IP. On the other hand, "127.0.0.1" is typically (may be OS dependent) only available on
    ///        the same device. If you do not require a fixed \b port, use 0 (zero) as a port to tell the server to pick
    ///        an arbitrary port that is available. The port can be queried via obx_sync_server_port() once the server
    ///        was started. \b Examples: "ws://0.0.0.0:9999" could be used during development (no certificate config
    ///        needed), while in a production system, you may want to use wss and a specific IP for security reasons.
    explicit SyncServer(Options& storeOptions, const std::string& url)
        : SyncServer(obx_sync_server(storeOptions.release(), url.c_str())) {}

    /// Rvalue variant of SyncServer(Options& storeOptions, const std::string& url) that works equivalently.
    explicit SyncServer(Options&& storeOptions, const std::string& url)
        : SyncServer(static_cast<Options&>(storeOptions), url) {}

    explicit SyncServer(Options& storeOptions, const void* flatOptions, size_t flatOptionsSize)
        : SyncServer(obx_sync_server_from_flat_options(storeOptions.release(), flatOptions, flatOptionsSize)) {}

    /// Rvalue variant of SyncServer(Options& storeOptions, const void* flatOptions, size_t flatOptionsSize)
    /// that works equivalently.
    explicit SyncServer(Options&& storeOptions, const void* flatOptions, size_t flatOptionsSize)
        : SyncServer(static_cast<Options&>(storeOptions), flatOptions, flatOptionsSize) {}

    SyncServer(SyncServer&& source) noexcept : cPtr_(source.cPtr_) {
        source.cPtr_ = nullptr;
        Guard lock(source.listeners_.mutex);
        std::swap(listeners_.change, source.listeners_.change);
    }

    /// Can't be copied, single owner of C resources is required (to avoid double-free during destruction)
    SyncServer(const SyncServer&) = delete;

    ~SyncServer() override {
        try {
            close();
        } catch (...) {
        }
    }

    /// The store that is associated with this server.
    Store& store() {
        OBX_VERIFY_STATE(store_);
        return *store_;
    }

    /// Closes and cleans up all resources used by this sync server. Does nothing if already closed.
    /// It can no longer be used afterwards, make a new sync server instead.
    void close() final {
        OBX_sync_server* ptr = cPtr_;
        cPtr_ = nullptr;
        store_.reset();
        if (ptr) {
            internal::checkErrOrThrow(obx_sync_server_close(ptr));
        }
    }

    /// Returns if this sync server is closed and can no longer be used.
    bool isClosed() override { return cPtr_ == nullptr; }

    /// Sets SSL certificate for the server to use. Use before start().
    void setCertificatePath(const std::string& path) {
        internal::checkErrOrThrow(obx_sync_server_certificate_path(cPtr(), path.c_str()));
    }

    /// Sets credentials for the server to accept. Use before start().
    /// @param creds SyncCredentials, e.g. a shared secret or another non-user-specific credential.
    /// @throws IllegalArgumentException for unsupported credentials types
    void setCredentials(const SyncCredentials& creds) {
        if (creds.type_ == OBXSyncCredentialsType_OBX_ADMIN_USER ||
            creds.type_ == OBXSyncCredentialsType_USER_PASSWORD) {
            throw obx::IllegalArgumentException("Use enableAuthenticationType() instead");
        }
        if (!creds.username_.empty() || !creds.password_.empty()) {
            throw obx::IllegalArgumentException("This function does not support username/password");
        }
        internal::checkErrOrThrow(obx_sync_server_credentials(
            cPtr(), creds.type_, creds.data_.empty() ? nullptr : creds.data_.data(), creds.data_.size()));
    }

    /// Sets credentials for the server to accept. Use before start().
    /// @param type The credentials type; it must not require additional data
    ///        (e.g. for shared secret, use setCredentials()).
    void enableAuthenticationType(OBXSyncCredentialsType type) {
        internal::checkErrOrThrow(obx_sync_server_enable_auth(cPtr(), type));
    }

    /// Sets the number of worker threads. Call before start().
    /// @param threadCount The default is "0" which is hardware-dependent, e.g. a multiple of CPU "cores".
    void setWorkerThreads(int threadCount) {
        internal::checkErrOrThrow(obx_sync_server_worker_threads(cPtr(), threadCount));
    }

    /// Sets a maximum size for sync history entries to limit storage: old entries are removed to stay below this limit.
    /// Deleting older history entries may require clients to do a full sync if they have not contacted the server for
    /// a certain time.
    /// @param maxSizeKb Once this maximum size is reached, old history entries are deleted (default 0: no limit).
    /// @param targetSizeKb If this value is non-zero, the deletion of old history entries is extended until reaching
    ///        this target (lower than the maximum) allowing deletion "batching", which may be more efficient.
    ///        If zero, the deletion already stops when reaching the max size (or lower).
    void setHistoryMaxSizeKb(uint64_t maxSizeKb, uint64_t targetSizeKb = 0) {
        internal::checkErrOrThrow(obx_sync_server_history_max_size_in_kb(cPtr(), maxSizeKb, targetSizeKb));
    }

    /// Enables schema version validation for clients during login; must be called before start().
    void clientSchemaValidationStrict() {
        internal::checkErrOrThrow(obx_sync_server_client_schema_validation_strict(cPtr()));
    }

    /// Once the sync server is configured, you can "start" it to start accepting client connections.
    /// This method triggers communication in the background and will return immediately.
    void start() { internal::checkErrOrThrow(obx_sync_server_start(cPtr())); }

    /// Stops this sync server. Does nothing if it is already stopped.
    void stop() { internal::checkErrOrThrow(obx_sync_server_stop(cPtr())); }

    /// Returns if this sync server is running
    bool isRunning() const { return obx_sync_server_running(cPtr()); }

    /// Returns a URL this server is listening on, including the bound port (see port().
    std::string url() const {
        return internal::checkedPtrOrThrow(obx_sync_server_url(cPtr()), "Can't get SyncServer bound URL");
    }

    /// Returns a port this server listens on. This is especially useful if the bindUri given to the constructor
    /// specified "0" port (i.e. automatic assignment).
    uint16_t port() const {
        uint16_t result = obx_sync_server_port(cPtr());
        if (result == 0) internal::throwLastError();
        return result;
    }

    /// Returns the number of clients connected to this server.
    uint64_t connections() const { return obx_sync_server_connections(cPtr()); }

    /// Get server runtime statistics.
    std::string statsString(bool includeZeroValues = true) const {
        const char* serverStatsString = obx_sync_server_stats_string(cPtr(), includeZeroValues);
        return internal::checkedPtrOrThrow(serverStatsString, "Can't get SyncServer stats string");
    }

    /// Get u64 value for sync server statistics.
    uint64_t statsValueU64(OBXSyncServerStats counterType) const {
        uint64_t value;
        internal::checkErrOrThrow(obx_sync_server_stats_u64(cPtr(), counterType, &value));
        return value;
    }

    /// Get double value for sync server statistics.
    double statsValueF64(OBXSyncServerStats counterType) const {
        double value;
        internal::checkErrOrThrow(obx_sync_server_stats_f64(cPtr(), counterType, &value));
        return value;
    }

    void setChangeListener(std::shared_ptr<SyncChangeListener> listener) {
        Guard lock(listeners_.mutex);

        // Keep the previous listener (if any) alive so the core may still call it before we finally switch.
        // TODO, this is implemented differently (more efficiently?) than client listeners, consider changing there too?
        listeners_.change.swap(listener);

        if (listeners_.change) {  // switch if a new listener was given
            obx_sync_server_listener_change(
                cPtr(),
                [](void* arg, const OBX_sync_change_array* cChanges) {
                    static_cast<SyncChangeListener*>(arg)->changed(cChanges);
                },
                listeners_.change.get());
        } else if (listener) {  // unset the previous listener, if set
            obx_sync_server_listener_change(cPtr(), nullptr, nullptr);
        }
    }

    void setObjectsMessageListener(std::shared_ptr<SyncObjectsMessageListener> listener) {
        Guard lock(listeners_.mutex);

        // Keep the previous listener (if any) alive so the core may still call it before we finally switch.
        listeners_.object.swap(listener);

        if (listeners_.object) {  // switch if a new listener was given
            obx_sync_server_listener_msg_objects(
                cPtr(),
                [](void* arg, const OBX_sync_msg_objects* cObjects) {
                    static_cast<SyncObjectsMessageListener*>(arg)->received(cObjects);
                },
                listeners_.object.get());
        } else if (listener) {  // unset the previous listener, if set
            obx_sync_server_listener_msg_objects(cPtr(), nullptr, nullptr);
        }
    }

    /// Broadcast the given 'objects message' from the server to all currently connected (and logged-in) clients.
    void send(SyncObjectsMessageBuilder&& message) {
        internal::checkErrOrThrow(obx_sync_server_send_msg_objects(cPtr(), message.release()));
    }

    // TODO temporary public until Admin has c++ APIs
    //    protected:
    OBX_sync_server* cPtr() const {
        OBX_sync_server* ptr = cPtr_;
        if (ptr == nullptr) throw IllegalStateException("Sync server was already closed");
        return ptr;
    }
};

/// A helper class that delegates C style function pointers to C++ class method invocations via user data.
/// Also, it provides makeFunctions() and registerProtocol().
template <typename CLIENT>
class CustomMsgClientDelegate {
public:
    static std::shared_ptr<CLIENT>* sharedPtrPtr(void* clientUserData) {
        return static_cast<std::shared_ptr<CLIENT>*>(clientUserData);
    }

    static std::shared_ptr<CLIENT> sharedPtr(void* clientUserData) {
        return obx::internal::toRef(sharedPtrPtr(clientUserData));
    }

    static void* delegateCreate(uint64_t clientId, const char* url, const char* certPath, void* userConfig) {
        auto client = std::make_shared<CLIENT>(clientId, url, certPath, userConfig);
        return new std::shared_ptr<CLIENT>(std::move(client));
    }

    static obx_err delegateStart(void* clientUserData) {
        try {
            sharedPtr(clientUserData)->start();
        } catch (...) {
            return OBX_ERROR_GENERAL;
        }
        return OBX_SUCCESS;
    }

    static void delegateStop(void* clientUserData) { sharedPtr(clientUserData)->stop(); }

    static void delegateJoin(void* clientUserData) { sharedPtr(clientUserData)->join(); }

    static void delegateShutdown(void* clientUserData) {
        sharedPtr(clientUserData)->shutdown();
        delete sharedPtrPtr(clientUserData);
    }

    static bool delegateConnect(void* clientUserData) { return sharedPtr(clientUserData)->connect(); }

    static void delegateDisconnect(bool clearOutgoingMessages, void* clientUserData) {
        sharedPtr(clientUserData)->disconnect(clearOutgoingMessages);
    }

    static bool delegateSendAsync(OBX_bytes_lazy* cBytes, void* clientUserData) {
        return sharedPtr(clientUserData)->sendAsync(BytesLazy(cBytes));
    }

    static void delegateClearOutgoingMessages(void* clientUserData) {
        sharedPtr(clientUserData)->clearOutgoingMessages();
    }

    /// Create a OBX_custom_msg_client_functions struct according to the defined template delegates.
    static OBX_custom_msg_client_functions makeFunctions() {
        OBX_custom_msg_client_functions functions{};
        functions.version = sizeof(OBX_custom_msg_client_functions);
        functions.func_create = &delegateCreate;
        functions.func_start = &delegateStart;
        functions.func_stop = &delegateStop;
        functions.func_join = &delegateJoin;
        functions.func_shutdown = &delegateShutdown;
        functions.func_connect = &delegateConnect;
        functions.func_disconnect = &delegateDisconnect;
        functions.func_send_async = &delegateSendAsync;
        functions.func_clear_outgoing_messages = &delegateClearOutgoingMessages;
        return functions;
    }

    /// Must be called to register a protocol for your custom messaging client. Call before starting a client.
    /// @param protocol the communication protocol to use, e.g. "tcp"
    static void registerProtocol(const char* protocol, void* configUserData = nullptr) {
        OBX_custom_msg_client_functions functions = makeFunctions();
        internal::checkErrOrThrow(obx_custom_msg_client_register(protocol, &functions, configUserData));
    }
};

/// Typically used together with CustomMsgClientDelegate e.g. to ensure a matching interface.
/// Subclasses represent a custom client.
/// \note At this point, the overridden methods must not throw unless specified otherwise.
/// \note All virtual methods are pure virtual; no default implementation (e.g. {}) is provided to ensure the
///       implementor is aware of all the interactions and thus shall explicitly provide at least empty implementations.
class AbstractCustomMsgClient {
    const uint64_t id_;

public:
    explicit AbstractCustomMsgClient(uint64_t id) : id_(id) {}

    virtual ~AbstractCustomMsgClient() = default;

    /// ID for this client instance (was passed via the constructor).
    uint64_t id() const { return id_; }

    /// Tells the client to prepare for starting (to be implemented by concrete subclass).
    virtual void start() = 0;

    /// The custom client shall do any preparations to stop (to be implemented by concrete subclass).
    /// E.g. signal asynchronous resources (e.g. threads, async IO, ...) to stop.
    /// Note that there's no need to wait for asynchronous resources here; better use join() for this.
    virtual void stop() = 0;

    /// Called after stop() to wait for asynchronous resources here (e.g. join any spawned threads).
    virtual void join() = 0;

    /// The custom client shall do any preparations to shut down (to be implemented by concrete subclass).
    /// Ensure that everything is ready for the custom client to be destroyed:
    /// the custom client will be deleted right after this call (by the CustomMsgClientDelegate).
    virtual void shutdown() = 0;

    /// Tells the client it shall start trying to connect (to be implemented by concrete subclass).
    /// @returns true if the operation was successful.
    /// @returns false in case the operation encountered an issue.
    virtual bool connect() = 0;

    /// Tells the client it shall disconnect (to be implemented by concrete subclass).
    /// @param clearOutgoingMessages if true clearOutgoingMessages() will be called.
    virtual void disconnect(bool clearOutgoingMessages) = 0;

    /// Enqueue a message for sending (to be implemented by concrete subclass).
    /// @param message the message bytes.
    /// @return true if the process of async sending was initiated (e.g. enqueued for processing).
    /// @return false if no attempt of sending data will be made (e.g. connection was already closed).
    virtual bool sendAsync(BytesLazy&& message) = 0;

    /// Clear all outgoing messages (to be implemented by concrete subclass).
    virtual void clearOutgoingMessages() = 0;

    /// The custom msg client must call this whenever a message is received from the server.
    /// @param messageData the message bytes.
    /// @param messageSize the number of message bytes.
    /// @returns true if the given message could be forwarded.
    /// @returns false in case the operation encountered an issue.
    bool forwardReceivedMessageFromServer(const void* messageData, size_t messageSize) {
        obx_err err = obx_custom_msg_client_receive_message_from_server(id_, messageData, messageSize);
        return internal::checkSuccessOrThrow(err);
    }

    /// The custom msg client must call this whenever the state (according to given enum values) changes.
    /// @param state The state to forward
    /// @returns true if the client was in a state that allowed the transition to the given state.
    /// @returns false if no state transition was possible from the current to the given state (e.g. an internal
    /// "closed" state was reached).
    bool forwardState(OBXCustomMsgClientState state) {
        obx_err err = obx_custom_msg_client_set_state(id_, state);
        return internal::checkSuccessOrThrow(err);
    }

    /// The custom msg client may call this if it has knowledge when a reconnection attempt makes sense,
    /// for example, when the network becomes available.
    /// @returns true if a reconnect was actually triggered and false otherwise.
    bool triggerReconnect() const {
        obx_err err = obx_custom_msg_client_trigger_reconnect(id_);
        return internal::checkSuccessOrThrow(err);
    }
};

/// A helper class that delegates C style function pointers to C++ class method invocations via user data.
/// Also, it provides makeFunctions() and registerProtocol().
template <typename SERVER, typename CONNECTION>
class CustomMsgServerDelegate {
public:
    static std::shared_ptr<SERVER>* sharedPtrPtr(void* serverUserData) {
        return static_cast<std::shared_ptr<SERVER>*>(serverUserData);
    }

    static std::shared_ptr<SERVER> sharedPtr(void* serverUserData) {
        return obx::internal::toRef(sharedPtrPtr(serverUserData));
    }

    static CONNECTION& refConnection(void* connectionUserData) {
        return obx::internal::toRef(static_cast<CONNECTION*>(connectionUserData));
    }

    static void* delegateCreate(uint64_t serverId, const char* url, const char* certPath, void* configUserData) {
        auto server = std::make_shared<SERVER>(serverId, url, certPath, configUserData);
        return new std::shared_ptr<SERVER>(std::move(server));
    }

    static obx_err delegateStart(void* serverUserData, uint64_t* outPort) {
        try {
            uint64_t port = sharedPtr(serverUserData)->start();
            if (outPort != nullptr) *outPort = port;
        } catch (...) {
            return OBX_ERROR_GENERAL;
        }
        return OBX_SUCCESS;
    }

    static void delegateStop(void* serverUserData) { sharedPtr(serverUserData)->stop(); }

    static void delegateShutdown(void* serverUserData) {
        sharedPtr(serverUserData)->shutdown();
        delete sharedPtrPtr(serverUserData);
    }

    static bool delegateClientConnSendAsync(OBX_bytes_lazy* cBytes, void* /*serverUserData*/,
                                            void* connectionUserData) {
        return refConnection(connectionUserData).sendAsync(BytesLazy(cBytes));
    }

    static void delegateClientConnClose(void* /*serverUserData*/, void* connectionUserData) {
        refConnection(connectionUserData).close();
    }

    static void delegateClientConnShutdown(void* connectionUserData) {
        refConnection(connectionUserData).shutdown();
        // Note: NOT deleting the connection here: it was created in user land, so we don't know how it was created
        //       there and if it was created at all... Thus, this must be taken care of in user land.
    }

    /// Create a OBX_custom_msg_server_functions struct according to the defined template delegates.
    static OBX_custom_msg_server_functions makeFunctions() {
        OBX_custom_msg_server_functions functions{};
        functions.version = sizeof(OBX_custom_msg_server_functions);
        functions.func_create = &delegateCreate;
        functions.func_start = &delegateStart;
        functions.func_stop = &delegateStop;
        functions.func_shutdown = &delegateShutdown;
        functions.func_conn_send_async = &delegateClientConnSendAsync;
        functions.func_conn_close = &delegateClientConnClose;
        functions.func_conn_shutdown = &delegateClientConnShutdown;
        return functions;
    }

    /// Must be called to register a protocol for your custom messaging server. Call before starting a server.
    /// @param protocol the communication protocol to use, e.g. "tcp"
    static void registerProtocol(const char* protocol, void* configUserData = nullptr) {
        OBX_custom_msg_server_functions functions = makeFunctions();
        internal::checkErrOrThrow(obx_custom_msg_server_register(protocol, &functions, configUserData));
    }
};

/// Typically used together with CustomMsgServerDelegate e.g. to ensure a matching interface.
/// Subclasses represent a connection of a custom server.
class AbstractCustomMsgConnection {
    const uint64_t serverId_;  ///< ID of the custom message server instance associated with this connection.
    uint64_t id_;              ///< Connection ID

public:
    explicit AbstractCustomMsgConnection(uint64_t serverId, uint64_t id = 0) : serverId_(serverId), id_(id) {}
    virtual ~AbstractCustomMsgConnection() = default;

    uint64_t serverId() const { return serverId_; }
    uint64_t id() const { return id_; }
    void setId(uint64_t id) { id_ = id; }

    /// The connection closing itself (to be implemented by concrete subclass).
    virtual void close() = 0;

    /// The connection shall shutdown; e.g. it may delete itself.
    /// Note that there is no "automatic" deletion triggered from the custom msg system:
    /// often, connections are intertwined with the server and thus deletion must be managed at the implementing side.
    virtual void shutdown() = 0;

    /// Offers bytes to be sent asynchronously to the client (to be implemented by concrete subclass).
    /// @param message the message bytes.
    /// @returns true if the operation was successful.
    /// @returns false in case the operation encountered an issue.
    virtual bool sendAsync(BytesLazy&& message) = 0;

    /// Clear all outgoing messages (to be implemented by concrete subclass).
    virtual void clearOutgoingMessages() = 0;
};

/// Used internally to decouple the lifetime of the user connection object from the one "managed" (created/deleted) by
/// AbstractCustomMsgServer/CustomMsgServerDelegate. This way, the user connection can be clear at any time.
class CustomMsgConnectionDelegate : public AbstractCustomMsgConnection {
    std::weak_ptr<AbstractCustomMsgConnection> delegate_;
    const bool deleteThisOnShutdown_;

public:
    explicit CustomMsgConnectionDelegate(uint64_t serverId,
                                         const std::shared_ptr<AbstractCustomMsgConnection>& connection,
                                         bool deleteThisOnShutdown)
        : AbstractCustomMsgConnection(serverId, 0),
          delegate_(connection),
          deleteThisOnShutdown_(deleteThisOnShutdown) {}

    ~CustomMsgConnectionDelegate() override = default;

    inline void close() override {
        std::shared_ptr<obx::AbstractCustomMsgConnection> delegate = delegate_.lock();
        if (delegate) delegate->close();
    };

    inline void shutdown() override {
        std::shared_ptr<obx::AbstractCustomMsgConnection> delegate = delegate_.lock();
        if (delegate) delegate->shutdown();
        if (deleteThisOnShutdown_) delete this;
    };

    inline bool sendAsync(BytesLazy&& message) override {
        std::shared_ptr<obx::AbstractCustomMsgConnection> delegate = delegate_.lock();
        return delegate && delegate->sendAsync(std::move(message));
    };

    inline void clearOutgoingMessages() override {
        std::shared_ptr<obx::AbstractCustomMsgConnection> delegate = delegate_.lock();
        if (delegate) delegate->clearOutgoingMessages();
    };
};

/// Typically used together with CustomMsgServerDelegate e.g. to ensure a matching interface.
/// Subclasses represent a custom server.
/// \note At this point, the overridden methods must not throw unless specified otherwise.
/// \note All virtual methods are pure virtual; no default implementation (e.g. {}) is provided to ensure the
///       implementor is aware of all the interactions and thus shall explicitly provide at least empty implementations.
class AbstractCustomMsgServer {
    const uint64_t id_;

public:
    explicit AbstractCustomMsgServer(const uint64_t id) : id_(id) {}
    virtual ~AbstractCustomMsgServer() = default;

    /// ID for this server instance (was passed via the constructor).
    uint64_t id() const { return id_; }

    /// The custom server shall do any preparations to start (to be implemented by concrete subclass).
    /// The implementation may throw an exception to signal that starting was not successful;
    /// note that exception specifics are ignored, e.g. the type and any exception message.
    /// @returns The custom server can optionally supply a "port";
    ///          the value is arbitrary and, for now, is only used for debug logs.
    virtual uint64_t start() = 0;

    /// The custom server shall do any preparations to stop (to be implemented by concrete subclass).
    /// E.g. signal asynchronous resources (e.g. threads, async IO, ...) to stop.
    /// Note that there's no need to wait for asynchronous resources here; better use shutdown() for this.
    virtual void stop() = 0;

    /// The custom server shall do any preparations to shut down (to be implemented by concrete subclass).
    /// Ensure that everything is ready for the custom server to be destroyed:
    /// the custom server will be deleted right after this call (by the CustomMsgServerDelegate).
    virtual void shutdown() = 0;

    /// Must be called from the custom server when a new client connection becomes available.
    /// If successful, the ID is also set at the given connection.
    /// @param connection will be held internally as a weak ptr, so it should affect its lifetime only mildly.
    ///        Only when a callback is delegated, it will have hold a strong (shared_ptr) reference for that time.
    /// @returns client connection ID (never 0; also set at the given connection)
    /// @throws Exception in case the operation encountered an exceptional issue
    inline uint64_t addConnection(const std::shared_ptr<AbstractCustomMsgConnection>& connection) {
        if (!connection) throw IllegalArgumentException("No connection was provided");
        auto delegate =
            std::unique_ptr<CustomMsgConnectionDelegate>(new CustomMsgConnectionDelegate(id(), connection, true));
        uint64_t connectionId = obx_custom_msg_server_add_client_connection(id(), delegate.get());
        internal::checkIdOrThrow(connectionId, "Could not add custom server connection");
        delegate->setId(connectionId);
        delegate.release();  // Safe to release now  // NOLINT(bugprone-unused-return-value)
        connection->setId(connectionId);
        return connectionId;
    }

    /// Must be called from the custom server when a client connection becomes inactive (e.g. closed) and can be
    /// removed.
    /// @param connectionId ID of the connection the messages originated from.
    /// @returns true if the given message could be forwarded.
    /// @returns false in case the operation encountered an issue.
    /// @throws Exception in case the operation encountered an exceptional issue
    inline bool removeConnection(uint64_t connectionId) {
        obx_err err = obx_custom_msg_server_remove_client_connection(id(), connectionId);
        return internal::checkSuccessOrThrow(err);
    }

    /// Short hand for removeConnection(connection.id()).
    inline bool removeConnection(const AbstractCustomMsgConnection& connection) {
        return removeConnection(connection.id());
    }

    /// The custom msg server must call this whenever a message is received from a client connection.
    /// @param connectionId ID of the connection the messages originated from.
    /// @param messageData the message bytes.
    /// @param messageSize the number of message bytes.
    /// @returns true if the given message could be forwarded.
    /// @returns false in case the operation encountered an issue.
    /// @throws Exception in case the operation encountered an exceptional issue
    inline bool forwardReceivedMessageFromClient(uint64_t connectionId, const void* messageData, size_t messageSize) {
        obx_err err = obx_custom_msg_server_receive_message_from_client(id(), connectionId, messageData, messageSize);
        return internal::checkSuccessOrThrow(err);
    }
};

/**@}*/  // end of doxygen group
}  // namespace obx
