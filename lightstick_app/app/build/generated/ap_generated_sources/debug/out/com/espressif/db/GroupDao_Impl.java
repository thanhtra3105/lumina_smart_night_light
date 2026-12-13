package com.espressif.db;

import android.database.Cursor;
import androidx.room.EntityDeletionOrUpdateAdapter;
import androidx.room.EntityInsertionAdapter;
import androidx.room.RoomDatabase;
import androidx.room.RoomSQLiteQuery;
import androidx.room.SharedSQLiteStatement;
import androidx.sqlite.db.SupportSQLiteStatement;
import com.espressif.ui.models.Group;
import java.lang.Override;
import java.lang.String;
import java.lang.SuppressWarnings;
import java.util.ArrayList;
import java.util.List;

@SuppressWarnings("unchecked")
public final class GroupDao_Impl implements GroupDao {
  private final RoomDatabase __db;

  private final EntityInsertionAdapter __insertionAdapterOfGroup;

  private final EntityDeletionOrUpdateAdapter __deletionAdapterOfGroup;

  private final SharedSQLiteStatement __preparedStmtOfDeleteAll;

  public GroupDao_Impl(RoomDatabase __db) {
    this.__db = __db;
    this.__insertionAdapterOfGroup = new EntityInsertionAdapter<Group>(__db) {
      @Override
      public String createQuery() {
        return "INSERT OR REPLACE INTO `group_table`(`groupId`,`group_name`,`node_list`) VALUES (?,?,?)";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, Group value) {
        if (value.getGroupId() == null) {
          stmt.bindNull(1);
        } else {
          stmt.bindString(1, value.getGroupId());
        }
        if (value.getGroupName() == null) {
          stmt.bindNull(2);
        } else {
          stmt.bindString(2, value.getGroupName());
        }
        final String _tmp;
        _tmp = StringArrayListConverters.fromArrayList(value.getNodeList());
        if (_tmp == null) {
          stmt.bindNull(3);
        } else {
          stmt.bindString(3, _tmp);
        }
      }
    };
    this.__deletionAdapterOfGroup = new EntityDeletionOrUpdateAdapter<Group>(__db) {
      @Override
      public String createQuery() {
        return "DELETE FROM `group_table` WHERE `groupId` = ?";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, Group value) {
        if (value.getGroupId() == null) {
          stmt.bindNull(1);
        } else {
          stmt.bindString(1, value.getGroupId());
        }
      }
    };
    this.__preparedStmtOfDeleteAll = new SharedSQLiteStatement(__db) {
      @Override
      public String createQuery() {
        final String _query = "DELETE FROM group_table";
        return _query;
      }
    };
  }

  @Override
  public void insertOrUpdate(Group group) {
    __db.beginTransaction();
    try {
      __insertionAdapterOfGroup.insert(group);
      __db.setTransactionSuccessful();
    } finally {
      __db.endTransaction();
    }
  }

  @Override
  public void delete(Group group) {
    __db.beginTransaction();
    try {
      __deletionAdapterOfGroup.handle(group);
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
  public List<Group> getGroupsFromStorage() {
    final String _sql = "SELECT * FROM group_table";
    final RoomSQLiteQuery _statement = RoomSQLiteQuery.acquire(_sql, 0);
    final Cursor _cursor = __db.query(_statement);
    try {
      final int _cursorIndexOfGroupId = _cursor.getColumnIndexOrThrow("groupId");
      final int _cursorIndexOfGroupName = _cursor.getColumnIndexOrThrow("group_name");
      final int _cursorIndexOfNodeList = _cursor.getColumnIndexOrThrow("node_list");
      final List<Group> _result = new ArrayList<Group>(_cursor.getCount());
      while(_cursor.moveToNext()) {
        final Group _item;
        final String _tmpGroupName;
        _tmpGroupName = _cursor.getString(_cursorIndexOfGroupName);
        _item = new Group(_tmpGroupName);
        final String _tmpGroupId;
        _tmpGroupId = _cursor.getString(_cursorIndexOfGroupId);
        _item.setGroupId(_tmpGroupId);
        final ArrayList<String> _tmpNodeList;
        final String _tmp;
        _tmp = _cursor.getString(_cursorIndexOfNodeList);
        _tmpNodeList = StringArrayListConverters.fromString(_tmp);
        _item.setNodeList(_tmpNodeList);
        _result.add(_item);
      }
      return _result;
    } finally {
      _cursor.close();
      _statement.release();
    }
  }
}
