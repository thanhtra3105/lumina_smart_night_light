package com.espressif.db;

import android.database.Cursor;
import androidx.room.EntityDeletionOrUpdateAdapter;
import androidx.room.EntityInsertionAdapter;
import androidx.room.RoomDatabase;
import androidx.room.RoomSQLiteQuery;
import androidx.room.SharedSQLiteStatement;
import androidx.sqlite.db.SupportSQLiteStatement;
import com.espressif.ui.models.EspNode;
import java.lang.Override;
import java.lang.String;
import java.lang.SuppressWarnings;
import java.util.ArrayList;
import java.util.List;

@SuppressWarnings("unchecked")
public final class NodeDao_Impl implements NodeDao {
  private final RoomDatabase __db;

  private final EntityInsertionAdapter __insertionAdapterOfEspNode;

  private final EntityDeletionOrUpdateAdapter __deletionAdapterOfEspNode;

  private final SharedSQLiteStatement __preparedStmtOfDeleteAll;

  public NodeDao_Impl(RoomDatabase __db) {
    this.__db = __db;
    this.__insertionAdapterOfEspNode = new EntityInsertionAdapter<EspNode>(__db) {
      @Override
      public String createQuery() {
        return "INSERT OR REPLACE INTO `node_table`(`nodeId`,`config_data`,`param_data`) VALUES (?,?,?)";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, EspNode value) {
        if (value.getNodeId() == null) {
          stmt.bindNull(1);
        } else {
          stmt.bindString(1, value.getNodeId());
        }
        if (value.getConfigData() == null) {
          stmt.bindNull(2);
        } else {
          stmt.bindString(2, value.getConfigData());
        }
        if (value.getParamData() == null) {
          stmt.bindNull(3);
        } else {
          stmt.bindString(3, value.getParamData());
        }
      }
    };
    this.__deletionAdapterOfEspNode = new EntityDeletionOrUpdateAdapter<EspNode>(__db) {
      @Override
      public String createQuery() {
        return "DELETE FROM `node_table` WHERE `nodeId` = ?";
      }

      @Override
      public void bind(SupportSQLiteStatement stmt, EspNode value) {
        if (value.getNodeId() == null) {
          stmt.bindNull(1);
        } else {
          stmt.bindString(1, value.getNodeId());
        }
      }
    };
    this.__preparedStmtOfDeleteAll = new SharedSQLiteStatement(__db) {
      @Override
      public String createQuery() {
        final String _query = "DELETE FROM node_table";
        return _query;
      }
    };
  }

  @Override
  public void insertOrUpdate(EspNode node) {
    __db.beginTransaction();
    try {
      __insertionAdapterOfEspNode.insert(node);
      __db.setTransactionSuccessful();
    } finally {
      __db.endTransaction();
    }
  }

  @Override
  public void delete(EspNode node) {
    __db.beginTransaction();
    try {
      __deletionAdapterOfEspNode.handle(node);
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
  public List<EspNode> getNodesFromStorage() {
    final String _sql = "SELECT * FROM node_table";
    final RoomSQLiteQuery _statement = RoomSQLiteQuery.acquire(_sql, 0);
    final Cursor _cursor = __db.query(_statement);
    try {
      final int _cursorIndexOfNodeId = _cursor.getColumnIndexOrThrow("nodeId");
      final int _cursorIndexOfConfigData = _cursor.getColumnIndexOrThrow("config_data");
      final int _cursorIndexOfParamData = _cursor.getColumnIndexOrThrow("param_data");
      final List<EspNode> _result = new ArrayList<EspNode>(_cursor.getCount());
      while(_cursor.moveToNext()) {
        final EspNode _item;
        _item = new EspNode();
        final String _tmpNodeId;
        _tmpNodeId = _cursor.getString(_cursorIndexOfNodeId);
        _item.setNodeId(_tmpNodeId);
        final String _tmpConfigData;
        _tmpConfigData = _cursor.getString(_cursorIndexOfConfigData);
        _item.setConfigData(_tmpConfigData);
        final String _tmpParamData;
        _tmpParamData = _cursor.getString(_cursorIndexOfParamData);
        _item.setParamData(_tmpParamData);
        _result.add(_item);
      }
      return _result;
    } finally {
      _cursor.close();
      _statement.release();
    }
  }
}
