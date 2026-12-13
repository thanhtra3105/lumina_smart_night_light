package com.espressif.db;

import android.database.Cursor;
import androidx.room.EntityDeletionOrUpdateAdapter;
import androidx.room.EntityInsertionAdapter;
import androidx.room.RoomDatabase;
import androidx.room.RoomSQLiteQuery;
import androidx.room.SharedSQLiteStatement;
import androidx.sqlite.db.SupportSQLiteStatement;
import com.espressif.ui.models.NotificationEvent;
import java.lang.Override;
import java.lang.String;
import java.lang.SuppressWarnings;
import java.util.ArrayList;
import java.util.List;

@SuppressWarnings("unchecked")
public final class NotificationDao_Impl implements NotificationDao {
  private final RoomDatabase __db;

  private final EntityInsertionAdapter __insertionAdapterOfNotificationEvent;

  private final EntityDeletionOrUpdateAdapter __deletionAdapterOfNotificationEvent;

  private final SharedSQLiteStatement __preparedStmtOfDeleteAll;

  public NotificationDao_Impl(RoomDatabase __db) {
    this.__db = __db;
    this.__insertionAdapterOfNotificationEvent = new EntityInsertionAdapter<NotificationEvent>(__db) {
      @Override
      public String createQuery() {
        return "INSERT OR REPLACE INTO `notification_table`(`notificationId`,`event_version`,`event_type`,`description`,`id`,`event_data`,`timestamp`,`notification_msg`) VALUES (nullif(?, 0),?,?,?,?,?,?,?)";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, NotificationEvent value) {
        stmt.bindLong(1, value.getNotificationId());
        if (value.getEventVersion() == null) {
          stmt.bindNull(2);
        } else {
          stmt.bindString(2, value.getEventVersion());
        }
        if (value.getEventType() == null) {
          stmt.bindNull(3);
        } else {
          stmt.bindString(3, value.getEventType());
        }
        if (value.getEventDescription() == null) {
          stmt.bindNull(4);
        } else {
          stmt.bindString(4, value.getEventDescription());
        }
        if (value.getEventId() == null) {
          stmt.bindNull(5);
        } else {
          stmt.bindString(5, value.getEventId());
        }
        if (value.getEventData() == null) {
          stmt.bindNull(6);
        } else {
          stmt.bindString(6, value.getEventData());
        }
        stmt.bindLong(7, value.getTimestamp());
        if (value.getNotificationMsg() == null) {
          stmt.bindNull(8);
        } else {
          stmt.bindString(8, value.getNotificationMsg());
        }
      }
    };
    this.__deletionAdapterOfNotificationEvent = new EntityDeletionOrUpdateAdapter<NotificationEvent>(__db) {
      @Override
      public String createQuery() {
        return "DELETE FROM `notification_table` WHERE `notificationId` = ?";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, NotificationEvent value) {
        stmt.bindLong(1, value.getNotificationId());
      }
    };
    this.__preparedStmtOfDeleteAll = new SharedSQLiteStatement(__db) {
      @Override
      public String createQuery() {
        final String _query = "DELETE FROM notification_table";
        return _query;
      }
    };
  }

  @Override
  public void insertOrUpdate(NotificationEvent notification) {
    __db.beginTransaction();
    try {
      __insertionAdapterOfNotificationEvent.insert(notification);
      __db.setTransactionSuccessful();
    } finally {
      __db.endTransaction();
    }
  }

  @Override
  public void delete(NotificationEvent notification) {
    __db.beginTransaction();
    try {
      __deletionAdapterOfNotificationEvent.handle(notification);
      __db.setTransactionSuccessful();
    } finally {
      __db.endTransaction();
    }
  }

  @Override
  public void deleteAll() {
    final SupportSQLiteStatement _stmt = __preparedStmtOfDeleteAll.acquire();
    __db.beginTransaction();
    try {
      _stmt.executeUpdateDelete();
      __db.setTransactionSuccessful();
    } finally {
      __db.endTransaction();
      __preparedStmtOfDeleteAll.release(_stmt);
    }
  }

  @Override
  public List<NotificationEvent> getNotificationsFromStorage() {
    final String _sql = "SELECT * FROM notification_table ORDER BY timestamp DESC";
    final RoomSQLiteQuery _statement = RoomSQLiteQuery.acquire(_sql, 0);
    final Cursor _cursor = __db.query(_statement);
    try {
      final int _cursorIndexOfNotificationId = _cursor.getColumnIndexOrThrow("notificationId");
      final int _cursorIndexOfEventVersion = _cursor.getColumnIndexOrThrow("event_version");
      final int _cursorIndexOfEventType = _cursor.getColumnIndexOrThrow("event_type");
      final int _cursorIndexOfEventDescription = _cursor.getColumnIndexOrThrow("description");
      final int _cursorIndexOfEventId = _cursor.getColumnIndexOrThrow("id");
      final int _cursorIndexOfEventData = _cursor.getColumnIndexOrThrow("event_data");
      final int _cursorIndexOfTimestamp = _cursor.getColumnIndexOrThrow("timestamp");
      final int _cursorIndexOfNotificationMsg = _cursor.getColumnIndexOrThrow("notification_msg");
      final List<NotificationEvent> _result = new ArrayList<NotificationEvent>(_cursor.getCount());
      while(_cursor.moveToNext()) {
        final NotificationEvent _item;
        _item = new NotificationEvent();
        final long _tmpNotificationId;
        _tmpNotificationId = _cursor.getLong(_cursorIndexOfNotificationId);
        _item.setNotificationId(_tmpNotificationId);
        final String _tmpEventVersion;
        _tmpEventVersion = _cursor.getString(_cursorIndexOfEventVersion);
        _item.setEventVersion(_tmpEventVersion);
        final String _tmpEventType;
        _tmpEventType = _cursor.getString(_cursorIndexOfEventType);
        _item.setEventType(_tmpEventType);
        final String _tmpEventDescription;
        _tmpEventDescription = _cursor.getString(_cursorIndexOfEventDescription);
        _item.setEventDescription(_tmpEventDescription);
        final String _tmpEventId;
        _tmpEventId = _cursor.getString(_cursorIndexOfEventId);
        _item.setEventId(_tmpEventId);
        final String _tmpEventData;
        _tmpEventData = _cursor.getString(_cursorIndexOfEventData);
        _item.setEventData(_tmpEventData);
        final long _tmpTimestamp;
        _tmpTimestamp = _cursor.getLong(_cursorIndexOfTimestamp);
        _item.setTimestamp(_tmpTimestamp);
        final String _tmpNotificationMsg;
        _tmpNotificationMsg = _cursor.getString(_cursorIndexOfNotificationMsg);
        _item.setNotificationMsg(_tmpNotificationMsg);
        _result.add(_item);
      }
      return _result;
    } finally {
      _cursor.close();
      _statement.release();
    }
  }
}
