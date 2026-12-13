package com.espressif.db;

import androidx.room.DatabaseConfiguration;
import androidx.room.InvalidationTracker;
import androidx.room.RoomOpenHelper;
import androidx.room.RoomOpenHelper.Delegate;
import androidx.room.util.TableInfo;
import androidx.room.util.TableInfo.Column;
import androidx.room.util.TableInfo.ForeignKey;
import androidx.room.util.TableInfo.Index;
import androidx.sqlite.db.SupportSQLiteDatabase;
import androidx.sqlite.db.SupportSQLiteOpenHelper;
import androidx.sqlite.db.SupportSQLiteOpenHelper.Callback;
import androidx.sqlite.db.SupportSQLiteOpenHelper.Configuration;
import java.lang.IllegalStateException;
import java.lang.Override;
import java.lang.String;
import java.lang.SuppressWarnings;
import java.util.HashMap;
import java.util.HashSet;

@SuppressWarnings("unchecked")
public final class EspDatabase_Impl extends EspDatabase {
  private volatile NodeDao _nodeDao;

  private volatile GroupDao _groupDao;

  private volatile NotificationDao _notificationDao;

  @Override
  protected SupportSQLiteOpenHelper createOpenHelper(DatabaseConfiguration configuration) {
    final SupportSQLiteOpenHelper.Callback _openCallback = new RoomOpenHelper(configuration, new RoomOpenHelper.Delegate(3) {
      @Override
      public void createAllTables(SupportSQLiteDatabase _db) {
        _db.execSQL("CREATE TABLE IF NOT EXISTS `node_table` (`nodeId` TEXT NOT NULL, `config_data` TEXT, `param_data` TEXT, PRIMARY KEY(`nodeId`))");
        _db.execSQL("CREATE TABLE IF NOT EXISTS `group_table` (`groupId` TEXT NOT NULL, `group_name` TEXT NOT NULL, `node_list` TEXT, PRIMARY KEY(`groupId`))");
        _db.execSQL("CREATE TABLE IF NOT EXISTS `notification_table` (`notificationId` INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, `event_version` TEXT, `event_type` TEXT, `description` TEXT, `id` TEXT, `event_data` TEXT, `timestamp` INTEGER NOT NULL, `notification_msg` TEXT)");
        _db.execSQL("CREATE TABLE IF NOT EXISTS room_master_table (id INTEGER PRIMARY KEY,identity_hash TEXT)");
        _db.execSQL("INSERT OR REPLACE INTO room_master_table (id,identity_hash) VALUES(42, \"f9e5ae615de407815eceec6261a89420\")");
      }

      @Override
      public void dropAllTables(SupportSQLiteDatabase _db) {
        _db.execSQL("DROP TABLE IF EXISTS `node_table`");
        _db.execSQL("DROP TABLE IF EXISTS `group_table`");
        _db.execSQL("DROP TABLE IF EXISTS `notification_table`");
      }

      @Override
      protected void onCreate(SupportSQLiteDatabase _db) {
        if (mCallbacks != null) {
          for (int _i = 0, _size = mCallbacks.size(); _i < _size; _i++) {
            mCallbacks.get(_i).onCreate(_db);
          }
        }
      }

      @Override
      public void onOpen(SupportSQLiteDatabase _db) {
        mDatabase = _db;
        internalInitInvalidationTracker(_db);
        if (mCallbacks != null) {
          for (int _i = 0, _size = mCallbacks.size(); _i < _size; _i++) {
            mCallbacks.get(_i).onOpen(_db);
          }
        }
      }

      @Override
      protected void validateMigration(SupportSQLiteDatabase _db) {
        final HashMap<String, TableInfo.Column> _columnsNodeTable = new HashMap<String, TableInfo.Column>(3);
        _columnsNodeTable.put("nodeId", new TableInfo.Column("nodeId", "TEXT", true, 1));
        _columnsNodeTable.put("config_data", new TableInfo.Column("config_data", "TEXT", false, 0));
        _columnsNodeTable.put("param_data", new TableInfo.Column("param_data", "TEXT", false, 0));
        final HashSet<TableInfo.ForeignKey> _foreignKeysNodeTable = new HashSet<TableInfo.ForeignKey>(0);
        final HashSet<TableInfo.Index> _indicesNodeTable = new HashSet<TableInfo.Index>(0);
        final TableInfo _infoNodeTable = new TableInfo("node_table", _columnsNodeTable, _foreignKeysNodeTable, _indicesNodeTable);
        final TableInfo _existingNodeTable = TableInfo.read(_db, "node_table");
        if (! _infoNodeTable.equals(_existingNodeTable)) {
          throw new IllegalStateException("Migration didn't properly handle node_table(com.espressif.ui.models.EspNode).\n"
                  + " Expected:\n" + _infoNodeTable + "\n"
                  + " Found:\n" + _existingNodeTable);
        }
        final HashMap<String, TableInfo.Column> _columnsGroupTable = new HashMap<String, TableInfo.Column>(3);
        _columnsGroupTable.put("groupId", new TableInfo.Column("groupId", "TEXT", true, 1));
        _columnsGroupTable.put("group_name", new TableInfo.Column("group_name", "TEXT", true, 0));
        _columnsGroupTable.put("node_list", new TableInfo.Column("node_list", "TEXT", false, 0));
        final HashSet<TableInfo.ForeignKey> _foreignKeysGroupTable = new HashSet<TableInfo.ForeignKey>(0);
        final HashSet<TableInfo.Index> _indicesGroupTable = new HashSet<TableInfo.Index>(0);
        final TableInfo _infoGroupTable = new TableInfo("group_table", _columnsGroupTable, _foreignKeysGroupTable, _indicesGroupTable);
        final TableInfo _existingGroupTable = TableInfo.read(_db, "group_table");
        if (! _infoGroupTable.equals(_existingGroupTable)) {
          throw new IllegalStateException("Migration didn't properly handle group_table(com.espressif.ui.models.Group).\n"
                  + " Expected:\n" + _infoGroupTable + "\n"
                  + " Found:\n" + _existingGroupTable);
        }
        final HashMap<String, TableInfo.Column> _columnsNotificationTable = new HashMap<String, TableInfo.Column>(8);
        _columnsNotificationTable.put("notificationId", new TableInfo.Column("notificationId", "INTEGER", true, 1));
        _columnsNotificationTable.put("event_version", new TableInfo.Column("event_version", "TEXT", false, 0));
        _columnsNotificationTable.put("event_type", new TableInfo.Column("event_type", "TEXT", false, 0));
        _columnsNotificationTable.put("description", new TableInfo.Column("description", "TEXT", false, 0));
        _columnsNotificationTable.put("id", new TableInfo.Column("id", "TEXT", false, 0));
        _columnsNotificationTable.put("event_data", new TableInfo.Column("event_data", "TEXT", false, 0));
        _columnsNotificationTable.put("timestamp", new TableInfo.Column("timestamp", "INTEGER", true, 0));
        _columnsNotificationTable.put("notification_msg", new TableInfo.Column("notification_msg", "TEXT", false, 0));
        final HashSet<TableInfo.ForeignKey> _foreignKeysNotificationTable = new HashSet<TableInfo.ForeignKey>(0);
        final HashSet<TableInfo.Index> _indicesNotificationTable = new HashSet<TableInfo.Index>(0);
        final TableInfo _infoNotificationTable = new TableInfo("notification_table", _columnsNotificationTable, _foreignKeysNotificationTable, _indicesNotificationTable);
        final TableInfo _existingNotificationTable = TableInfo.read(_db, "notification_table");
        if (! _infoNotificationTable.equals(_existingNotificationTable)) {
          throw new IllegalStateException("Migration didn't properly handle notification_table(com.espressif.ui.models.NotificationEvent).\n"
                  + " Expected:\n" + _infoNotificationTable + "\n"
                  + " Found:\n" + _existingNotificationTable);
        }
      }
    }, "f9e5ae615de407815eceec6261a89420", "313070b54c060c0ce4d46272b3803417");
    final SupportSQLiteOpenHelper.Configuration _sqliteConfig = SupportSQLiteOpenHelper.Configuration.builder(configuration.context)
        .name(configuration.name)
        .callback(_openCallback)
        .build();
    final SupportSQLiteOpenHelper _helper = configuration.sqliteOpenHelperFactory.create(_sqliteConfig);
    return _helper;
  }

  @Override
  protected InvalidationTracker createInvalidationTracker() {
    return new InvalidationTracker(this, "node_table","group_table","notification_table");
  }

  @Override
  public void clearAllTables() {
    super.assertNotMainThread();
    final SupportSQLiteDatabase _db = super.getOpenHelper().getWritableDatabase();
    try {
      super.beginTransaction();
      _db.execSQL("DELETE FROM `node_table`");
      _db.execSQL("DELETE FROM `group_table`");
      _db.execSQL("DELETE FROM `notification_table`");
      super.setTransactionSuccessful();
    } finally {
      super.endTransaction();
      _db.query("PRAGMA wal_checkpoint(FULL)").close();
      if (!_db.inTransaction()) {
        _db.execSQL("VACUUM");
      }
    }
  }

  @Override
  public NodeDao getNodeDao() {
    if (_nodeDao != null) {
      return _nodeDao;
    } else {
      synchronized(this) {
        if(_nodeDao == null) {
          _nodeDao = new NodeDao_Impl(this);
        }
        return _nodeDao;
      }
    }
  }

  @Override
  public GroupDao getGroupDao() {
    if (_groupDao != null) {
      return _groupDao;
    } else {
      synchronized(this) {
        if(_groupDao == null) {
          _groupDao = new GroupDao_Impl(this);
        }
        return _groupDao;
      }
    }
  }

  @Override
  public NotificationDao getNotificationDao() {
    if (_notificationDao != null) {
      return _notificationDao;
    } else {
      synchronized(this) {
        if(_notificationDao == null) {
          _notificationDao = new NotificationDao_Impl(this);
        }
        return _notificationDao;
      }
    }
  }
}
