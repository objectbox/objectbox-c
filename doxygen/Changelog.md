[TOC]

ObjectBox C and C++ API Changelog
=================================

6.0.0-rc2 (2026-12-20)
----------------------
* Queries: "in" (one of) conditions on indexed integer properties (int, long, date, relation) now use the index
  instead of checking all objects.
* New query hint `obx_qb_ignore_index()` (C++: `QueryBuilder::ignoreIndex()`): the previous condition is checked per
  object instead of using the index of its property.
  This speeds up broad conditions (matching most objects), especially as filters of a vector search:
  e.g. with an indexed filter matching all of 100k objects, a search took 33x the time of the unfiltered search,
  and 1.6x with the hint. Not meant for narrow filters, which are better served by the index.
  Built queries switch it with `obx_query_param_ignore_index()` and `obx_query_param_alias_ignore_index()`
  (C++: `Query::setParameterIgnoreIndex()`), e.g. depending on the values of the condition.
* New `obx_txn_is_top_level()` checks if a transaction is a top level (not nested) one, e.g. to know if
  `obx_txn_success()` commits; C++: `Transaction::isTopLevel()`
* New `obx_txn_is_read_only()` checks if a transaction was created as a read transaction;
  C++: `Transaction::isReadOnly()`
* Fixed concurrent write transactions failing a commit and then blocking all other writers
* Fixed indexes missing objects after a model update added a property along with its index: values that objects
  already had for that property were not indexed, so queries using the index (also vector search) did not find them.
  Objects have such values e.g. if they were synced from peers using a newer model, or if the property was removed
  and added again. Note: this applies to model updates from this version on; it does not repair existing indexes.
* Fixed stale index entries when an indexed property value of an object changed from zero (or an empty string) to
  null: queries using the index still found the object by its old value, and the entry also stayed when the object
  was removed. Note: this does not repair existing index entries.
* Fixed the order of query results by a float or double property having null values: nulls are first by default,
  but came after negative values and zero
* Windows: closing a store while a transaction or query was still active waited too long for it to finish
  (e.g. 16 s instead of 1 s for a transaction)
* C++: `Query::find()` and `Query::findUniquePtrs()` throw if the query fails; they returned an empty or incomplete
  result before
* C++: `Query::findWithScores()` throws if the query fails; it crashed before
* Vector search: improved caching of vectors, e.g. in concurrent situations
* `download.sh`: works on Windows without `unzip` installed (uses `tar.exe`)
* `download.sh`: fixed installing the library on macOS if the directory `/usr/local/lib` does not exist: the script
  created a file of that name instead and failed ("Error installing the library - not found").
  If you have this file, remove it.

### Sync

* Mesh Sync: diagnostic data of a mesh node as JSON, e.g. to find separated groups of nodes: connected peers,
  the latest stored TX logs, stats and endpoints; also the node's library and protocol versions.
  See `obx_mesh_diagnostics_json()` (C++: `Mesh::diagnosticsJson()`).
* Mesh Sync: a mesh census collects the diagnostic data from all reachable nodes.
  An optional listener gets the census so far whenever new reports arrived.
  Nodes can be configured to only forward census requests or to drop them.
  See `obx_mesh_request_census()`, `obx_mesh_census_listener_remove()` and `obx_mesh_opt_census_mode()`
  (C++: `Mesh::requestCensus()`, `MeshOptions::censusMode()`).
* **Breaking:** Mesh Sync uses a new protocol version (3): nodes do not connect to nodes of previous versions
* Mesh Sync: improved topology; nodes now choose their connections so that separated groups of nodes join
* Mesh Sync: with sync filters, changes arriving via the server now also reach nodes that are only in the mesh
* Mesh Sync: the sync flag `OBXSyncFlags_DebugLogMesh` logs connections at info level (so release builds include
  them too), e.g. discoveries, connects, disconnects and rejected peers with the reason.
* Sync client: tells the server again when all its outgoing changes were acknowledged, so the server can clean up
  the data it keeps for this client to detect changes sent twice. This did not work since version 5.0.

6.0.0-rc (2026-11-13)
---------------------
### Highlights

* Faster vector search, typically 2-4x, while using 1/8 of the memory
* Late init of vector properties params at runtime (e.g. the number of dimensions)
* Nearest neighbor (vector) search now allows filtering by other properties
* Sync: efficient resync, e.g. after changing client variables
* Sync: P2P Mesh Sync to exchange data without a server

### Vector search

* Vector quantization with TurboQuant enables much faster searches while preserving quality
  * TurboQuant4 (TQ4) is the new default for HNSW in-memory vectors: 1/8 of the memory of full-precision (f32) vectors,
    i.e. 8x the vectors fit in the same memory
  * The persisted vectors remain f32: changing the quantization requires no data migration and no re-indexing
  * Faster searches at the same recall (0.9-0.99): 1.5-2.4x on MNIST (784 dimensions), NYTimes (256) and
    DBpedia OpenAI embeddings (1536); about the same (0.9-1.25x) on lower dimensions like SIFT (128) and GloVe (100)
  * Faster index builds: 1.3-2.9x, growing with the dimensions
  * Searches rescore with f32 vectors (from search level 4 on), so the results keep exact distances
  * Other quantization types (`OBXHnswQuantType`): ScalarQuant8 (SQ8, 1/4 of the f32 memory; the most accurate
    estimates; for low to medium dimensions) and TurboQuant with 1, 1.5, 2 and 3 bits (to save memory at high
    dimensions)
* Faster vector search without quantization: 1.2-2.8x the search speed of ObjectBox 5.3.2 (same parameters and recall);
  also faster index builds (e.g. 1.9x for GloVe)
* Simplified vector search configuration: instead of tuning HNSW parameters like M, efConstruction and ef yourself,
  choose one of 10 levels from fast to high quality (recall), handpicked from benchmarks on several public datasets
  * Search levels (`OBXHnswSearchLevel`): trade search speed for quality per query (`obx_qb_vector_search_level()`,
    `obx_query_param_vector_search_level()`) or per index (`obx_model_property_index_hnsw_search_level()`;
    default: `OBXHnswSearchLevel_L4_Balanced`)
  * Build levels (`OBXHnswBuildLevel`, `obx_model_property_index_hnsw_build_level()`): trade indexing time and memory
    for graph quality; for data that does not reach your recall target at the highest search levels
  * The individual parameters remain available for fine-tuning; new are oversampling and rescoring,
    per query (e.g. `obx_query_param_vector_rescore_factor()`) and
    per index (e.g. `obx_model_property_index_hnsw_quantization_rescore_factor()`)
  * C++: `QueryBuilder::vectorSearchLevel()`, `Query::setParameterSearchLevel()` and matching setters for the
    individual parameters
* Late init for HNSW indexes with dimensions (and other parameters) known only at runtime,
  e.g. if the embedding model is chosen at runtime: flag the index in the model (`OBXHnswFlags_LateInit`) and
  set its parameters after opening the store with `obx_store_hnsw_index_init()` (C++: `Store::initHnswIndex()`);
  they are persisted and can be changed later (e.g. for another embedding model)
* Nearest neighbor search with other conditions (filters) now returns the nearest among the matching objects
  (previously: the nearest of all objects, of which only the matching ones remained, often fewer than requested).
  Few candidates are searched by brute force; otherwise, the graph search accepts only matching objects.
  Both limits are tunable per index and per query (C and C++), e.g.
  `obx_model_property_index_hnsw_brute_force_max_candidates()` (default: 10,000 candidates) and
  `obx_model_property_index_hnsw_filtered_search_max_nodes()` (default: 25,000 explored nodes)
* The default indexing search count (efConstruction) is now 128 instead of 100,
  e.g. on NYTimes: 1.55x the search speed at a recall of 0.9, and a maximum recall of 0.960 instead of 0.947.
  Existing indexes keep their value (unless specified) and are not re-indexed.
* Faster removal of objects from HNSW indexes at similar search quality: 7-45x the speed of ObjectBox 5.3.2
  (e.g. with TQ4 per removal: MNIST 1.4 -> 0.19 ms, NYTimes 16.9 -> 0.38 ms)
* Reproducible HNSW graph builds, e.g. for tests: `obx_model_property_index_hnsw_random_seed()` seeds the random
  levels of new nodes (default: a random seed)
* **Breaking:** removed `OBXHnswFlags_ReparationLimitCandidates` (removals are fast now; the flag is ignored if set)

### General improvements and changes 

* WebAssembly (WASM): the library is now built as part of releases;
  also updated the Emscripten toolchain, reducing the binary size significantly
* Admin: modernized user interface based on Vue.js 3 and Material Design 3
* Admin: optimized pages now loading faster
* Android: log messages now use the logcat tag "ObjectBox" (previously "Box")
* **Breaking:** removed previously deprecated functions from the C API:
  * `obx_debug_log()` and `obx_debug_log_enabled()`: use `obx_log_level_set()` and `obx_log_level_get()` instead
  * `obx_qb_contains_key_value_string()`: use `obx_qb_equals_key_value_string()` instead
  * `obx_qb_any_equals_string()`: use `obx_qb_contains_element_string()` instead
* **Breaking:** removed previously deprecated members from the C++ API:
  * `Options(OBX_model*)` constructor: use `Options().model(model)` instead
  * `Store::debugLog()` and `Store::debugLogEnabled()`: use `Store::logLevelSet()` and `Store::logLevelGet()` instead
  * String vector query condition `contains()`: use `containsElement()` instead
  * `Sync::client(store, url, credentials)`: use the builder instead,
    e.g. `Sync::client(store).url(url).credentials(credentials).build()`
* Closing a store with an open transaction created in the same thread now aborts the transaction with a warning
  instead of entering an infinite loop (still a programming error to avoid)
* New query parameter setters for flex key/value conditions with int and double values:
  `obx_query_param_key_value_int()`, `obx_query_param_key_value_double()` and their alias variants
* Internal fixes and improvements

### Sync

* New Mesh Sync API: peer-to-peer (P2P) synchronization between sync clients without a central server
  * C: configure via `obx_mesh_opt_*()` and `obx_sync_opt_mesh()`;
    access the running mesh via `obx_sync_mesh()` and `obx_mesh_*()`
  * C++: new `MeshOptions` and `Mesh` classes, `SyncBuilder::mesh()` and `SyncClient::mesh()`
  * Allows other ObjectBox bindings like Swift to integrate their platform to implement mesh sync
* New resync: reconciles a client with the server while keeping local data and only transferring the differences
  (compares object IDs and content hashes; requires a server supporting sync protocol V12)
  * C: `obx_sync_resync()`; C++: `SyncClient::requestResync()`
  * Advanced tuning (typically not needed): `obx_sync_opt_resync_assumed_changes()` and
    `obx_sync_resync_assumed_changes()`; C++: `SyncBuilder::resyncAssumedChanges()` and
    `SyncClient::setResyncAssumedChanges()`
* Changed sync filters (e.g. changed filter variables) now resync instead of resetting the client's data
  (V12 servers); `obx_sync_filter_variables_apply()` reconnects to apply changed variables
* C++: new `SyncClient::requestFullSync()` (wraps `obx_sync_full()`)
* C++: fixed `SyncClient::removeFilterVariable()` removing all filter variables instead of the given one
* C++: fixed registering a `SyncClientErrorListener` (the error callback was bound to the wrong listener object)

5.3.2 (2026-05-05)
------------------
* Fixed a corner case with "unique replace on conflict" and absent (e.g. null) sync clock value
* Internal fixes and improvements

5.3.1 (2026-03-26)
------------------
* Critical fix for sync clock handling without preset clock values (null)
* Helper functions to extract timestamps from sync clock values

5.3.0 (2026-03-23)
------------------
**Warning:** Do not use sync clock properties in this version; use 5.3.1 instead!
When putting an object with a sync clock that had no value set (e.g., "null"), it triggered a severe bug.  

* Change log level at runtime, i.e. `obx_log_level_set()`/`obx_log_level_get()`
* New log level "trace" for most internal details
* Log level "verbose" can now be enabled (debug log builds only)
* **Breaking:** `OBXLogLevel` enum values changed; recompile with new header if you used these
  (previously 10/20/30/40/50 for Verbose..Error, now 0-10 matching the runtime log level).
* Admin: Status tab "Count and Sizes" now only counts all objects on click to preserve resources
* Admin: Status tab "Count and Sizes" now has a sum row at the bottom
* Admin: Status tab "System and Info" now shows additional information
  * Process memory / RSS
  * Database size and free disk size
  * CPU counts and loads

### Sync

* Conflict resolution via sync clock and sync precedence (allows last win with custom conflict resolution)
* Fix bad Sync client state after multiple full sync messages were interrupted
* Fix adding indexes to Sync types

5.2.0 (2026-03-06)
------------------
* Admin: new "Counts and Sizes" view (via Status page) to give an overview over all types their object counts and sizes
* Admin: refresh button for the data view
* Admin: fix reload via browser to stay on the page
* Admin: schema view to display flags as text
* (Minor) performance improvements of HNSW vector search on Linux ARM targets

### Sync

* Sync protocol version 10
* Update client sync filters variables when online
* Clients report errors to the server
* Add OBXSyncFlags_SkipInvalidTxOps
 
5.1.0 (2026-01-19)
------------------
* Fix for deleting transactions in non-owner threads with open relation cursors
* Admin: the Schema view now shows if external name of types and properties if configured
* Admin: the Schema view now shows the type as text (e.g. "String") instead of the internal type ID
* Internal updates

### Sync

* New Sync protocol V8: using new clients also require a server update
* Remove-operations with object content for Sync filters (optional setting; sync flag)
* Introduce options based Sync client creation (new C API)
* Add DebugLogTxLogs sync flag to log TX log processing on the client side
* Add SkipInvalidTxOps sync flag to skip invalid operations in a TX log on the client side;
  errors are logged and the TX is only partially applied.
* Remove superfluous sync listener triggers when sync filters "report updates" (SKIP_TX)
* Sync clients compress earlier: reduces disk storage for outgoing data
* Reworked SSL certificates for Apple platforms
* Removed support for older Sync protocol versions before 2024-09; protocol V5+ is now required

5.0.0 (2025-11-27)
------------------

### User-Specific Data Sync

* Sync filters: define server-side filter expression to sync individual data for each sync user.
  This is also known as "user-specific data sync" and requires Sync clients version 5.0.
* Client variables: clients may define key/value pairs that can be used in sync filters

### New supported platform: Windows ARM64

* Besides x86 and x64, ObjectBox for Windows now also supports ARM64

### Sync

* Sync clients may now provide certificate locations for SSL (TLS) connections

### Fixes

* Fixed clearing 1:N backlinks for IDs larger than 32-bit (setting backlink ID to 0 on the "1" side)
* In-memory with WAL file: improved error handling
* Safeguard against undefined behavior by panicking in rare illegal usage patterns that are not recoverable.
  I.e. deleting a (write) transaction in a non-owner thread cannot be safely handled in any other way.
* Various small improvements and updates under the hood.

### Examples

* Make each example self-contained, you can e.g. copy an example's directory as a starting point for your own app
* Add a convenient `build.sh` script to each example that works the same way across examples,
  e.g. `./build.sh run` to build and run the example in one step
* Make sources more readable (refactorings, added additional comments)
* The Task sync example moved to [ObjectBox Sync Examples](https://github.com/objectbox/objectbox-sync-examples)

4.3.1 (2025-07-28)
------------------
* Cursor/Query: deleting a cursor (e.g. in a non-creator thread) waits for any query to finish 
* Query: added safety check to detect using a deleted query instance
* Admin: fix displaying some string values twice
* Add a few missing allocation failure checks 
* Internal improvements, e.g. updated dependencies and compiler to new major versions

4.3.0 (2025-05-12)
------------------
* Windows: msvc runtime is now embedded to avoid incompatible msvcp140.dll (e.g. those shipped with some JDKs)
* External property types (via MongoDB connector): JsonToNative to support sub (embedded/nested) documents/arrays in MongoDB 
* External property types (via MongoDB connector): support ID mapping to UUIDs (v4 and v7)
* Admin: add class and dependency diagrams to the schema page (view and download)
* Admin: improved data view for large vectors by displaying only the first elements and the full vector in a dialog
* Admin: detects images stored as bytes and shows them as such (PNG, GIF, JPEG, SVG, WEBP)

### Sync

* Add "Log Events" for important server events, which can be viewed on new Admin page
* Detect and ignore changes for objects that were put but were unchanged
* The limit for message size was raised to 32 MB
* Transactions above the message size limit will already fail on the client now (to better enforce the limit)
* C++: add missing APIs for JWT token credentials

4.2.0 (2025-03-04)
------------------
* Extended the model by external names and types:
  allows defining a different name for an external database, which ObjectBox syncs with.

This prepares upcoming features for our [MongoDB Sync Connector](https://sync.objectbox.io/mongodb-sync-connector). 

4.1.0 (2025-01-28)
------------------
* New query conditions for map properties (via flex properties):
  now supports key/value pairs for inequality conditions (e.g. greater than, less than) for string,
  integer and floating point values
* Vector search: add "Geo" distance type for longitude/latitude pairs
* Various internal improvements

### Sync

* Add JWT authentication
* Sync clients can now send multiple credentials for login

4.0.3 (2024-11-11)
------------------
* CMake Integration with ObjectBox Generator 4.0.0 

4.0.2 (2024-10-15)
------------------
* Made closing the store more robust; e.g. it waits for ongoing queries and transactions to finish
  (please still ensure to clean up properly on your side, this is an additional safety net)
* Made Box API more robust when racing against store closing
* Improved C++ APIs for nearest neighbor search (query building etc.)
* Some minor HNSW performance improvements
* Add "vectorsearch-cities" example

### Sync

* Fixed a serious regression; please update to the latest version asap!
* Added a special compression for tiny transactions
* Embedded clusters (note: the cluster feature may not come with all editions of the library)
* Add FlatBuffers based configuration for Sync Server

4.0.1 (2024-07-17)
------------------
* Query: "visit with score" added, so you can consume vector search results one-by-one with a visitor callback 

4.0.0 (2024-05-15)
------------------
* ObjectBox now supports vector search ("vector database") to enable efficient similarity searches.
  This is particularly useful for AI/ML/RAG applications, e.g. image, audio, or text similarity.
  Other use cases include semantic search or recommendation engines.
  See https://docs.objectbox.io/ann-vector-search for details.
* Adjusting the version number to match the core version (4.0); we will be aligning on major versions from now on.

0.21.0 (2024-02-13)
-------------------
* In-memory databases (prefix the directory option with "memory:")

### Sync

* Use "ObjectBox Admin" users as Sync users (permission-based) 
* New client/server statistics API
* New server API to enable authenticators
* Sync server: support for sync permissions, blocks client updates with no write permission
* Added sync-level login/write permissions for Admin Users DB and Web-UI  
* New client API for username/password credentials
* New client-side error listener API; 
  initially reports "receive-only" downgrade due to no write permissions.

0.20.0 (2023-12-11)
-------------------
* Added OBXFeature_Backup to query for the feature's availability
* Internal: added a DB store abstraction layer (another announcement about this will follow)
* Tree API: fix for meta IDs vs. IDs
* Various internal improvements

### Sync

* Sync clients may now supply multiple URLs; for each connection attempt a random one is chosen.
  This allows for client-side load balancing and failover with an ObjectBox Sync cluster.

0.19.0 (2023-09-04)
-------------------
* New K/V validation option on opening the store
* Additions cursor API: get current ID, ID-based seeks (seek to first ID, seek to next ID)
* Support scalar vector types with basic queries (APIs only, no generator support)
* Various tree API improvements, e.g. introspection
* Minor API clean up: e.g. using int types for bit flags not enums
* Fixes query link condition in combination with some "or" conditions
* Fixes query "less" condition for case-sensitive strings with value indexes (default is hashed index)
* Updated Linux toolchain; now requires glibc 2.28 or higher (and GLIBCXX_3.4.25);
  e.g. the following minium versions are fine: Debian Buster 10 (2019), Ubuntu 20.04, RHEL 8 (2019)
* Various internal improvements
* Sync: various additions and improvements (client and server)

0.18.1 (2023-01-30)
-------------------
Recommended bugfix release, generally recommended to update.

* Fixes "Could not put (-30786)", which may occur in some corner cases on some platforms.

0.18.0 (2022-10-31)
-------------------
* Date properties can now be tagged as expiration time, which can then be easily evicted
* Tree API: various additions and improvements, e.g. OBXTreeOptionFlags to configure the tree behavior 
* New query condition to match objects that have a given number of relations
* New "max data size" store setting
* Enabled stricter compiler settings 
* Added stacktraces on errors (Linux only; very lightweight as it uses external addr2line or llvm-symbolizer)
* Added log callback for most important logs
* Consolidated "user data" passing as the last parameter
* Various internal improvements

### C++

* Added BoxTypeless, QueryBuilderBase and QueryBase:
  these can be used without generated code and template types.
* New APIs to get the schema IDs for entity types and properties
* Added two methods to Store to await asynchronous processing
* Added "internal" namespace so that internal members do not spill into the obx namespace 
* Move more implementations to OBX_CPP_FILE

### Sync

* Custom protocols for Sync: plugin your own messaging protocol, which ObjectBox Sync will run on 
* Improvements to run Sync Server with limited disk space (e.g. on small devices)
* Tree Sync improvements; e.g. consolidate conflicts
* WebSockets (sync protocol) is now a feature, which can be turned off (special build version)
* Performance optimizations

0.17.0 (2022-06-15)
-------------------
* Added a "weak store" API providing weak reference for stores (typically used by background threads)
* Added Store ID API, e.g. getting a store by its ID
* Various internal improvements including minor optimizations for binary size and performance

### C++

* New "OBX_CPP_FILE" define to place declarations in a single .cpp/.cc file: improves compilation time and results
* New "Exception" base class for all thrown exceptions
* Various internal improvements, e.g. a "internal" namespace to better distinguish from userland API

0.16.0 (2022-05-06)
-------------------
* Allow UTF-8 for database directories on Windows (available for other platforms before)
* Various internal improvements

### C++

* Promoted `Options` to a top level class, as nested classes cannot be declared forward
* New `#define` to disable FlatBuffers includes to simplify new project setup
* Rename `Exception` to `DbException`
* Minor improvements

0.15.2 (2022-02-15)
-------------------
* Add store cloning
* Fix attaching to a reopened store

0.15.1 (2022-01-25)
-------------------
* Fix non-unique indexes triggering unique constraint violations in corner cases (introduced in 0.15.0)
* Minor performance improvements with hashed indexes
* Admin UI now supports multiple sessions to the same host using different ports (session ID via HTTP request)

### Sync

* Performance improvements for compression and decompression

0.15.0 (2021-12-09)
-------------------
* New "Flex" data type that can contain data of various types like integers, floating points, strings, lists and maps 
* New query conditions for Flex lists to find a specific element
* New query conditions for Flex maps to find elements with a specific key or key/value pair
* New unique on-conflict strategy: replace conflicting objects (OBXPropertyFlags_UNIQUE_ON_CONFLICT_REPLACE)
* New functions to attach to existing stores using only the file path (in the same process)
* New APIs for ObjectBox Admin, the web based UI (formerly known as Object Browser): obx_admin_*
* Minor performance improvements for indexed access
* Major performance improvements for tree/GraphQL queries
* ARM binaries are now built for minimal size reducing the library size significantly
* New "no_reader_thread_locals" store option
* Enable debug logging (requires a special build)
* API: Type for query offsets and limits was changed from uint64_t to size_t
* API: rarely used obx_txn_mark_success() was removed; use obx_txn_success()
* API: feature checks consolidated to only use obx_has_feature()
* Many internal improvements
* Core version 3.0.1-2021-12-09

### Sync

* New API for embedded server mode: obx_sync_server_* (implementation available on request)

0.14.0 (2021-05-13)
-------------------
* change `obx_query_prop_count()` to respect case-sensitivity setting when counting distinct strings
* change `OBXSyncCredentialsType` values to start at 1
* add `obx_query_find_first()` to get a first object matching the query
* add `obx_query_find_unique()` to get the only object matching the query
* add `obx_async_put_object4()` accepting a put_mode
* updated ARMv7hf toolchain, now requires GLIBC v2.28 (e.g. Raspbian 10, Ubuntu 20.04)
* semi-internal Dart APIs: add query streaming and finalizers

0.13.0 (2021-03-16)
-------------------
* add Sync binary library variants for all supported platforms
* add MacOS universal binary library, supporting Intel x64 and Apple Silicon arm64
* split Sync symbols out of objectbox.h/pp into objectbox-sync.h/pp
* add Sync server-time getter, listener and local-to-server diff info - to access server time info on clients
* add Sync heartbeat interval configuration and an option to send one immediately
* semi-internal: update Dart/Flutter SDK to v2.0

0.12.0 (2021-02-05)
-------------------
* add Linux ARMv8 (aarch64) native binary library
* add `obx_sync_*` APIs (actual functionality is only available in a sync-enabled version; see https://objectbox.io/sync/)  
* add `obx_has_feature()`, and `OBXFeature` enum: please use these instead of the following, now deprecated functions:
  `obx_supports_bytes_array()`, `obx_supports_time_series()`, and `obx_sync_available()`
* add `obx_remove_db_files()` to delete database files in a given directory  
* add optional `OBXEntityFlags_SHARED_GLOBAL_IDS` for `SYNC_ENABLED` entities  
* semi-internal: add custom async callback APIs for Dart/Flutter language binding

0.11.0 (2020-11-12)
-------------------
* update CMakeLists.txt to simplify integration for users, e.g. with `FetchContent`,
  see the updated [installation docs](https://cpp.objectbox.io/installation#objectbox-library)
* rename `objectbox-cpp.h` to `objectbox.hpp`
* change cursor and box read functions `get/first/current/next` `void**` argument to `const void**`
* change multiple Query and QueryBuilder functions `int count` argument to `size_t count`
* change observer signatures (`obx_err` return value and `size_t count` argument)
* change C++ Store Options to a "builder" pattern and expose all available options 
* new obx_model_entity_flags()
* new obx_opt_async_*() to configure Async box behavior
* new C++ AsyncBox and Box::async() to expose asynchronous operations
* new QueryBuilder greater-or-equal/less-or-equal functions for integers and floats
* new obx_query_offset_limit() setter for offset and limit in a single call
* new obx_sync_available() to check whether the loaded runtime library supports [ObjectBox Sync](https://objectbox.io/sync)   
* clean up linter warnings in the examples and `objectbox.h(pp)`

0.10.0 (2020-08-13)
-------------------
C++ API queries and model classes for more feature-rich generated code.
C-API cleanup & docs updates, including the following changes (some of them breaking due to renames):

##### Misc
* new property type: DateNano for datetime with nanosecond precision
* new store options obx_opt_*()
  * validate_on_open - to validate the database during openining
  * put_padding_mode - configure the padding used by your flatbuffers implementation
  * use_previous_commit - roll-back the database to the previously committed version
  * read_only - open the database in the read only mode
  * debug_flags - configure debug logging

##### Cursor
* remove obx_cursor2(), use obx_cursor() in combination with obx_store_entity_id()
* rename obx_cursor_put_mode() to obx_cursor_put4()
* obx_cursor_put() drops the last parameter `checkForPreviousValue` and introduced a complementary obx_cursor_put_new()
* remove obx_cursor_put_padded()
* rename obx_cursor_backlink_bytes() to obx_cursor_backlinks()
* rename obx_cursor_ts_limits() to obx_cursor_ts_min_max()
* rename obx_cursor_ts_limits_range() to obx_cursor_ts_min_max_range()
  
##### Box  
* rename obx_box_put() to obx_box_put5()
* rename obx_box_put_object() to obx_box_put_object4()
* change obx_box_put_many to fail when any of the individual inserts/updates fails and new obx_box_put_many5() to override this behavior
* new obx_box_store() to get access to OBX_store* owning the given box
* new obx_box_insert() obx_box_update() for for insert and update semantics, same as put mode arg in obx_box_put5()
* new obx_box_put() without a mode argument (defaults to PUT) 
* new obx_box_put_object() without a mode argument (defaults to PUT) 
* new obx_box_ts_min_max() for time-series databases
* new obx_box_ts_min_max_range() for time-series databases

##### Async
* rename obx_async_put_mode() to obx_async_put5()
* rename obx_async_id_put() to obx_async_put_object()
* rename obx_async_id_insert() to obx_async_insert_object()

##### Query builder
* obx_qb_{type}_{operation}() function naming changes to obx_qb_{operation}_{type}(), e.g. obx_qb_int_equal() becomes obx_qb_equals_int()
* obx_qb_{operation}_{type}() functions taking multiple arguments have an "s" at the end, indicating plural, e.g. obx_qb_in_int64s()
* operation `equal` becomes `equals`, `greater` becomes `greater_than`, `less` becomes `less_than` 
* obx_qb_greater_than_string() drops `with_equal` argument in favor of the new obx_qb_greater_or_equal_string() function
* obx_qb_less_than_string() drops `with_equal` argument in favor of the new obx_qb_less_or_equal_string() function
* change obx_qb_in_strings() argument `const char* values[]` changes to `const char* const values[]`, 
  i.e. const array of const char pointers
* obx_qb_greater_than_bytes() drops `with_equal` argument in favor of the new obx_qb_greater_or_equal_bytes() function
* obx_qb_less_than_bytes() drops `with_equal` argument in favor of the new obx_qb_less_or_equal_bytes() function

##### Query
Limit and offset are now part of the query state instead of function arguments, therefore:
* new obx_query_offset() and obx_query_limit() set persistent offset/limit for all future calls to other query functions
* obx_query_find(), obx_query_visit(), obx_query_find_ids(), as well as the cursor alternatives, 
  all drop `offset` and `limit` arguments
* note: some query functions, such as count/remove don't support non-zero offset/limit yet.
* obx_query_{type}_param() function naming changes to obx_query_param_{type}(), e.g. obx_query_string_param() 
  becomes obx_query_param_string() or obx_query_param_strings() for the plural variant 
* obx_query_{type}_param_alias() function naming changes to obx_query_param_alias_{type}(), e.g. obx_query_string_param_alias() 
  becomes obx_query_param_alias_string()
* obx_query_param_strings() and obx_query_param_alias_strings() argument `const char* values[]`  
  changes to `const char* const values[]`, i.e. const array of const char pointers
* obx_query_prop_{type}_find() function naming changes to obx_query_prop_find_{type}s(), with an "s" indicating the return 
  type is plural, e.g. obx_query_prop_find_strings
* remove deprecated obx_query_prop_distinct_string()

0.9.2 (2020-06-30)
------------------
* Rename obx_cursor_ts_limits() to obx_cursor_ts_min_max()
* Add C++ APIs for query links and TS min/max

0.9.1 (2020-06-23)
------------------
* C++ interface improvements:
  * Box::getOptional() overloads returning std::optional
  * Box::put() overloads taking vectors of std::unique_ptr and std::optional
  * Query methods: find(), findIds(), count(), remove(), ...
  * Ensure double-free can't happen (added explicit copy & move constructors)
* Fixed Windows exported symbols - recently added APIs were missing
* New obx_cursor_put_object4() to allow passing a PutMode
* Make *_close() functions consistently accept nullptr 

0.9.0 (2020-06-18)
------------------
* C++ API added: see include/objectbox-cpp.h
* Initial time series support (ObjectBox TS only)
* New "put object" functions that e.g. handle ID assignment
* Several internal improvements, e.g. query links are resolved faster 

0.8.2 (2020-01-13)
------------------
* Fix ARM build incorrectly returning TRUE in obx_supports_bytes_array()
  
0.8.1 (2019-12-12)
------------------
* Bug fix for obx_box_rel_get_ids(), which did return wrong IDs in some cases (please update!)
* Several refinements on property queries, for example:
  * Maintain floating point point semantics on aggregates, e.g. infinity + 1 == infinity (no overflow)
  * Allow aggregates on Date type properties
  * Return negative counts if results were obtained using a short cut (API change to int64_t*)

0.8.0 (2019-12-05)
------------------
* Property queries compute sums and averages more precisely (improved algorithms and wider types)
* Property queries now consider unsigned types
* Added an additional out parameter for count obx_query_prop_*() 
* Added put alternatives to "put" with cursor: obx_cursor_insert() and obx_cursor_update()
* Added obx_query_clone() to allow clones to run in parallel on separate threads

0.7.2 (2019-10-30)
------------------
* new obx_store_wrap() (use with Java version 2.4.1) 
* Minor fixes

0.7.1 (2019-10-16)
------------------
* Query performance improvements
* Improved API docs
* Minor fixes

0.7.0 (2019-09-09)
------------------
* Added observers to listen to data changes (e.g. obx_observe())
* Added obx_last_error_pop() to get and reset the last error
* Added obx_box_rel_get_backlink_ids() to get backlinks of standalone relations
* iOS and macOS related improvements; e.g. obx_posix_sem_prefix_set() for sand-boxed macOS apps
* Better resilience for passing in NULL for many functions
* Improved API docs
    * Quite a few functions got comments
    * Online API docs (Doxygen)  
* Minor fixes

### (Breaking) Changes

* **obx_txn_success(txn) now also closes the transaction making a subsequent obx_txn_close(txn) unnecessary and illegal.**
  Please adjust your code using one of two possibilities (depending on your code flow):
   * drop `obx_txn_close(txn)` after calling `obx_txn_success(txn)`, or
   * replace `obx_txn_success(txn)` with `obx_txn_mark_success(txn, true)` if you want to keep `obx_txn_close(txn)`
* Function renames to drop "create" postfix:
  obx_query_builder(), obx_query(), obx_cursor(), obx_model(), obx_bytes_array(), obx_id_array()
* Property queries API clean up using a OBX_query_prop struct 

0.6.0 (2019-07-15)
------------------
* Box API is now on a par with Cursor API.
  The Box API is usually preferred because it comes with implicit transaction management. 
  * Boxes don't have to be closed anymore (obx_box_close() removed) 
  * Basic operations like obx_box_get(), obx_box_put_many(), obx_box_remove()
  * Relation operations
* Transactions can now be created recursively.
  The most outer transaction defines the transaction scope for the database.
* New async API (OBX_async struct) including put, insert, update and remove operations
* Added property queries with results referring to single property (not complete objects).
  Note: APIs will change with next release.
* Several smaller improvements; e.g.
  obx_query_* functions don't require a cursor anymore, added obx_store_await_async_submitted(), ...

### (Breaking) Changes

* The OBX_store_options struct is now private
  * Build OBX_store_options using obx_opt()
  * Set options using obx_opt_*()
* Transactions functions were renamed and changed to recursive semantics. E.g.:
  * Create transactions with obx_txn_write() or obx_txn_read()
  * Mark as successful using obx_txn_success() instead of committing
* Renamed obx_box_create() to obx_box()
* Renamed obx_query_* functions to obx_query_cursor_*

0.5.0 (2019-02-21)
------------------
Additions

* unsigned support for numeric types using `OBXPropertyFlags_UNSIGNED`
* string vector support (FlatBuffers `[string]`)
* `qb_strings_contain()` checks whether a string vector contains a given string
* `remove_db_files()` removes the database in the given directory
* `supports_bytes_array()` provides info if you can use functions to get whole data sets at once
* `model_relation()` to define standalone many-to-many relations between two entities
* `cursor_rel_put()`, `remove()`, `ids()` to add, remove & get standalone relations
* `qb_link_property()`, `qb_backlink_property()` to query across property based (to-one) relation links
* `qb_link_standalone()`, `qb_backlink_standalone()` to query across standalone many-to-many relation links
* `cursor_put_padded()` in case your FlatBuffers data is not divisible by 4
* `cursor_seek()` to point to the the element with given id (and also check if that element exists)
* `corsor_current()` to get the data of the current element (similar to `cursor_first()`, `next()`)
* `query_visit()` to traverse over the query results and call the provided callback on each item
         
Changes:

* prefix defined constants (enums) with OBX
* `model_*` functions now always return the first error (as it may be the cause of other follow-up errors as well)
* `box_put_async()` now takes timeout in milliseconds (previously it was a fixed number)
* `query_find()` & query_find_ids() now also take offset & limit as arguments (pass 0s for previous behavior)
* renamed `qb_parameter_alias()` to `qb_param_alias()`
* renamed `query_describe_parameters()` to `query_describe_params()`
* renamed `query_to_string()` to `query_describe()`
* `query_*_param()` and `query_*_params_in()` now take `entity_id` as an argument (you can pass 0 for queries without relation links)

0.4.1 (2018-12-17)
------------------
* Works on Ubuntu 16+

0.4.0 (2018-11-27)
------------------
* Add obx_cursor_count_max and obx_cursor_is_empty can be a high-performance alternative to obx_cursor_count
* Preemptive throttling for async puts

0.3.0 (2018-11-12)
------------------
* ARM support (v6 and v7)
* New typedefs : obx_id, obx_schema_id, obx_uid, obx_err
* Added obx_cursor_get_all as an alternative to iterating over all objects

0.2.0 (2018-09-12)
------------------
* Added queries (obx_qb_* and obx_query_*)
* Added property based relations one-to-many relations

0.1.0 (2018-09-04)
------------------
Initial release
